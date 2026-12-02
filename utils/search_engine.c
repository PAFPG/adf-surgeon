#include "search_engine.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adf_operations.h"
#include "archives/archive_adapter.h"
#include "archives/7z.h"
#include "color.h"
#include "globals.h"
#include "hashes/crc32.h"
#include "hashes/entropy.h"
#include "pl_enc.h"
#include "search_token.h"
#include "utils.h"
#include "utils-file.h"
#include "version_parse.h"

/*
 * NOTE ON MATCHING: this file owns the "does entry E match the search?" logic
 * against extracted buffers and listing metadata. Token/sector matching against
 * a raw ADF (search.c's match_* family) is applied by opening the ADF via the
 * adapter and matching its listing/content -- see search_match_content. The
 * legacy per-sector token path stays in search.c for now and is invoked by the
 * command when the top-level target is a bare ADF; the walk here covers the
 * file-oriented modes (name/size/disk-name/content/crc32) uniformly across all
 * container formats.
 */

bool search_context_init(SearchContext*             ctx,
                         const FileSearchArguments* params,
                         Token* tokens, int token_count,
                         CommandStats* stats) {
    bool valid = true;
    memset(ctx, 0, sizeof(*ctx));
    ctx->params = params;
    ctx->tokens = tokens;
    ctx->token_count = token_count;
    ctx->stats = stats;

    if (params->mode_file_name) {
        valid = search_pattern_init(&ctx->file_name_matcher,
                                    params->file_name_pattern,
                                    params->file_name_regex,
                                    !params->case_insensitive) &&
                valid;
    }
    if (params->mode_disk_name) {
        valid = search_pattern_init(&ctx->disk_name_matcher,
                                    params->disk_name_pattern,
                                    params->disk_name_regex,
                                    !params->case_insensitive) &&
                valid;
    }
    if (params->mode_file_content && params->file_content_regex) {
        valid = search_pattern_init(&ctx->file_content_matcher,
                                    (const char*)params->search_query,
                                    true,
                                    !params->case_insensitive) &&
                valid;
    }
    return valid;
}

bool search_path_uses_streaming_archive(const SearchContext* ctx,
                                        const char* path, uint64_t file_size) {
#ifdef __linux__
    (void)ctx;
    (void)path;
    (void)file_size;
    return false; /* The built-in adapters operate on memory buffers only. */
#else
    const char* extension;

    if (!ctx || !ctx->params || !path || file_size < FILE_STREAMING_THRESHOLD_BYTES) {
        return false;
    }
    extension = get_file_extension(path);
    return extension && Archive7z_IsArchiveExtension(extension);
#endif
}

static bool search_wants_content(const SearchContext* ctx) {
    return ctx->params->mode_file_content || ctx->params->mode_file_crc32;
}

static bool search_existing_file_matches_crc(const char* path, uint32_t crc) {
    if (!file_exists(path)) return false;

    mem_buffer_t existing = file_read_binary(path);
    bool         matches = existing.data && calculate_crc32(existing) == crc;
    mem_buffer_free(&existing);
    return matches;
}

static bool search_format_version_date(const char* date, char* output, size_t output_size) {
    static const char* months[] = {
      "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    unsigned int day;
    unsigned int month_number;
    unsigned int year;
    char         month[4];

    if (!date) return false;

    if (sscanf(date, "%u.%u.%u", &day, &month_number, &year) == 3) {
        if (day == 0 || day > 31 || month_number == 0 || month_number > 12) return false;
        if (year < 100) year += year >= 80 ? 1900 : 2000;
        return snprintf(output, output_size, "%04u-%02u-%02u", year, month_number, day) > 0;
    }

    if (sscanf(date, "%u %3s %u", &day, month, &year) != 3 || day == 0 || day > 31) {
        return false;
    }

    for (unsigned int index = 0; index < sizeof(months) / sizeof(months[0]); index++) {
        if (_stricmp(month, months[index]) == 0) {
            return snprintf(output, output_size, "%04u-%02u-%02u", year, index + 1, day) > 0;
        }
    }

    return false;
}

#define CRUNCHED_ENTROPY_THRESHOLD 7.0
#define CRUNCHED_MIN_SIZE 512

static bool search_build_collection_path(const char*  output_dir,
                                         const char*  name,
                                         mem_buffer_t content,
                                         bool         is_adf,
                                         uint32_t     crc,
                                         char*        output_path,
                                         size_t       output_path_size) {
    if (!output_dir || !output_path || output_path_size == 0) return false;

    const char*          source_name = name && *name ? get_last_path_component(name) : "match.bin";
    const char*          safe_name = sanitize_amiga_filename(source_name);
    char                 file_name[MAX_PATH_LENGTH];
    amiga_version_info_t version;
    if (snprintf(file_name, sizeof(file_name), "%s", safe_name) < 0) return false;
    for (char* character = file_name; *character; ++character) {
        *character = (char)tolower((unsigned char)*character);
    }

    if (!is_adf && find_amiga_version(&content, &version)) {
        char        base_name[MAX_PATH_LENGTH];
        char        extension[MAX_PATH_LENGTH] = "";
        char        date[16];
        char        version_name[MAX_PATH_LENGTH];
        char        version_name_tag[MAX_PATH_LENGTH + 2] = "";
        char        description_tag[MAX_PATH_LENGTH + 2] = "";
        const char* last_dot = strrchr(file_name, '.');
        int         written;

        if (last_dot) {
            snprintf(extension, sizeof(extension), "%s", last_dot);
        }
        snprintf(base_name, sizeof(base_name), "%s", file_name);
        snprintf(version_name, sizeof(version_name), "%s", sanitize_amiga_filename(version.name));
        if (last_dot) {
            base_name[last_dot - file_name] = '\0';
        }
        if (_stricmp(file_name, version_name) != 0 && _stricmp(base_name, version_name) != 0) {
            snprintf(version_name_tag, sizeof(version_name_tag), "[%s]", version_name);
        }
        snprintf(base_name, sizeof(base_name), "%s", file_name);
        if (version.description[0]) {
            snprintf(description_tag, sizeof(description_tag), "[%s]",
                     sanitize_amiga_filename(version.description));
        }
        if (search_format_version_date(version.date, date, sizeof(date))) {
            written = snprintf(file_name, sizeof(file_name), "%s (%s)[v%s]%s%s[%08x]%s",
                               base_name, date, version.version, version_name_tag, description_tag,
                               (unsigned int)crc, extension);
        } else {
            written = snprintf(file_name, sizeof(file_name), "%s [v%s]%s%s[%08x]%s",
                               base_name, version.version, version_name_tag, description_tag,
                               (unsigned int)crc, extension);
        }
        if (written < 0 || (size_t)written >= sizeof(file_name)) return false;
    } else {
        char        base_name[MAX_PATH_LENGTH];
        char        extension[MAX_PATH_LENGTH] = "";
        const char* last_dot = strrchr(file_name, '.');
        bool        is_crunched = !is_adf && content.size >= CRUNCHED_MIN_SIZE &&
                           calculate_entropy(content) >= CRUNCHED_ENTROPY_THRESHOLD;
        int written;

        if (last_dot) {
            snprintf(extension, sizeof(extension), "%s", last_dot);
        }
        snprintf(base_name, sizeof(base_name), "%s", file_name);

        written = snprintf(file_name, sizeof(file_name),
                           is_crunched ? "%s [crunched][%08x]%s" : "%s [%08x]%s",
                           base_name, (unsigned int)crc, extension);
        if (written < 0 || (size_t)written >= sizeof(file_name)) return false;
    }

    int written = snprintf(output_path, output_path_size, "%s\\%s", output_dir, file_name);
    if (written < 0 || (size_t)written >= output_path_size) return false;
    if (!file_exists(output_path)) return true;
    if (search_existing_file_matches_crc(output_path, crc)) return false;

    return false;
}

static void search_collect_buffer(SearchContext* ctx,
                                  const char*    output_dir,
                                  const char*    name,
                                  mem_buffer_t   content,
                                  bool           is_adf) {
    if (!ctx || test_run || !output_dir || !content.data || content.size == 0) return;

    char     output_path[MAX_PATH_LENGTH];
    uint32_t crc = calculate_crc32(content);
    if (!search_build_collection_path(output_dir, name, content, is_adf, crc, output_path, sizeof(output_path))) {
        return;
    }

    if (write_data_to_file(output_path, content) != FN_OK) {
        fprintf(stderr, "Error collecting file: %s\n", output_path);
        return;
    }

    if (is_adf) {
        if (ctx->stats) ctx->stats->collected_adfs++;
    } else {
        if (ctx->stats) ctx->stats->collected_files++;
    }
}

static void search_collect_adf(SearchContext* ctx, const char* name, VfsNode* node) {
    if (!ctx->params->collect_adfs_dir || !node) return;

    ADF_File* adf = (ADF_File*)vfs_node_as_adf(node);
    if (!adf || !adf->data || adf->filesize == 0) return;

    char output_name[MAX_PATH_LENGTH];
    snprintf(output_name, sizeof(output_name), "%s",
             name && *name ? get_last_path_component(name) : "match.adf");

    char* extension = strrchr(output_name, '.');
    if (extension) {
        strcpy(extension, ".adf");
    } else {
        strncat(output_name, ".adf", sizeof(output_name) - strlen(output_name) - 1);
    }

    search_collect_buffer(ctx,
                          ctx->params->collect_adfs_dir,
                          output_name,
                          mem_buffer_borrow(adf->data, adf->filesize),
                          true);
}

/* Does this entry's content need to be read for the active search? name/size
 * modes never do; content/crc32 do, but only when the name passes the optional
 * content_name_filter (so "content in files matching X" reads only those). */
static bool search_needs_entry_content(const SearchContext* ctx, const VfsEntry* entry) {
    if (!search_wants_content(ctx)) return false;
    if (entry->kind == VFS_ENTRY_DIR || entry->size == 0) return false;
    if (ctx->content_name_filter) {
        return search_pattern_matches(&ctx->file_name_matcher, entry->name);
    }
    return true;
}

/* Match an entry's metadata (name / size). Returns matches added. */
static size_t search_match_metadata(SearchContext* ctx, const VfsEntry* entry, const char* container_name) {
    const FileSearchArguments* p = ctx->params;
    size_t                     added = 0;

    if (p->mode_file_name &&
        search_pattern_matches(&ctx->file_name_matcher, entry->name)) {
        if (show_messages) {
            printf("%sFound%s: \"%s%s%s\" (%zu B) in %s%s%s\n",
                   C_GOOD, C_RST, C_FOUND_FILE, get_string_safe_to_display((char*)entry->name), C_RST,
                   entry->size, C_GOOD, container_name, C_RST);
        }
        added++;
    }

    if (p->mode_file_size && entry->size >= p->file_size_min && entry->size <= p->file_size_max) {
        if (show_messages) {
            printf("%sFound%s: \"%s%s%s\" (%zu B) in %s%s%s\n",
                   C_GOOD, C_RST, C_FOUND_FILE, get_string_safe_to_display((char*)entry->name), C_RST,
                   entry->size, C_GOOD, container_name, C_RST);
        }
        added++;
    }

    return added;
}

/* Match an entry's already-extracted content (string/hex/crc32). */
static size_t search_match_content(SearchContext* ctx, const VfsEntry* entry,
                                   mem_buffer_t content, const char* container_name) {
    const FileSearchArguments* p = ctx->params;
    size_t                     added = 0;
    size_t                     content_offset = 0;

    if (p->file_content_range_set) {
        if (p->file_content_range_start >= content.size) return 0;
        content_offset = p->file_content_range_start;
        if (p->file_content_range_end != SIZE_MAX && p->file_content_range_end < content.size) {
            content.size = p->file_content_range_end;
        }
        content.data += content_offset;
        content.size -= content_offset;
    }

    if (p->mode_file_content && content.size > 0 &&
        (p->file_content_regex || content.size >= p->search_query_size) &&
        p->search_query_size > 0) {
        // Preserve the legacy behaviour: when a Polish encoding table is active,
        // translate the extracted bytes before matching so accented text lines
        // up with the query. Translate a COPY -- the caller reuses `content`
        // unchanged to probe/recurse into nested containers, so mutating the
        // original would corrupt a nested archive that we also content-search.
        mem_buffer_t search_buf = content;
        mem_buffer_t translated = mem_buffer_init();
        if (pl_enc != NULL) {
            translated = mem_buffer_alloc(content.size);
            if (translated.data) {
                memcpy(translated.data, content.data, content.size);
                translated.size = content.size;
                translate_buffer_to_pl(&translated);
                search_buf = translated;
            }
        }
        int offset = p->file_content_regex
                         ? (search_pattern_matches_buffer(&ctx->file_content_matcher, &search_buf) ? 0 : -1)
                         : adf_search_buffer_offset(&search_buf, p->search_query, p->search_query_size);
        mem_buffer_free(&translated);
        if (offset != -1) {
            offset += (int)content_offset;
            if (show_messages) {
                printf("%sFound%s: \"%s%s%s\" (%zu B, offset: $%02x) in %s%s%s\n",
                       C_GOOD, C_RST, C_FOUND_FILE, get_string_safe_to_display((char*)entry->path), C_RST,
                       entry->size, offset, C_GOOD, container_name, C_RST);
            }
            added++;
        }
    }

    if (p->mode_file_crc32 && content.size > 0) {
        uint32_t crc = calculate_crc32(content);
        if (crc == p->file_crc32) {
            if (show_messages) {
                printf("%sFound%s: \"%s%s%s\" (%zu B, CRC32: %08x) in %s%s%s\n",
                       C_GOOD, C_RST, C_FOUND_FILE, get_string_safe_to_display((char*)entry->path), C_RST,
                       entry->size, crc, C_GOOD, container_name, C_RST);
            }
            added++;
        }
    }

    return added;
}

/* Match the container's own disk label (ADF/DMS). Applied once per node. */
static size_t search_match_disk_name(SearchContext* ctx, VfsNode* node, const char* container_name) {
    const FileSearchArguments* p = ctx->params;
    if (!p->mode_disk_name) return 0;

    /* Disk name is an ADF property; only the ADF adapter can supply it. We keep
     * this out of the generic VfsEntry model and read it directly when the node
     * exposes an ADF. For non-ADF containers there is simply no disk name. */
    ADF_File* adf = (ADF_File*)vfs_node_as_adf(node);
    if (!adf) return 0;
    if (adf->is_nodos || adf->rootblock_sector < 0) return 0;

    DiskLabels labels = adf_get_disk_labels(adf, 0);
    if (strlen(labels.label) == 0) return 0;
    if (!search_pattern_matches(&ctx->disk_name_matcher, labels.label)) return 0;

    if (show_messages) {
        printf("%sFound:%s [%s%s%s] %s@ %s%s%s\n",
               C_GOOD, C_RST, C_FIL, labels.label, C_RST, C_UN, C_GOOD, container_name, C_RST);
    }
    return 1;
}

/* Sector/token search: applies to the container itself when it is ADF-backed.
 * This is how token/string/hex modes reach nested ADFs (rar -> adf -> ...): the
 * engine is the single recursion owner, so any ADF surfaced at any depth gets
 * matched here. */
static size_t search_match_sectors(SearchContext* ctx, VfsNode* node, const char* container_name) {
    if (ctx->token_count <= 0 || !ctx->tokens) return 0;

    ADF_File* adf = (ADF_File*)vfs_node_as_adf(node);
    if (!adf) return 0;

    int error_code = FN_OK;
    int result = adf_search_with_tokens(adf, ctx->tokens, ctx->token_count, &error_code);
    if (error_code != FN_OK) {
        ctx->error_code = error_code;
        ctx->stop = true;
        return 0;
    }
    if (result > 0 && show_messages) {
        printf("%sFound%s: %d token match(es) in %s\n", C_GOOD, C_RST, result, container_name);
    }
    return result > 0 ? (size_t)result : 0;
}

/* Cheap name-based hint: is this entry worth extracting to try descending into
 * as a nested container? Mirrors the extensions the adapters recognise. The
 * walker still confirms with vfs_probe on the actual bytes before recursing, so
 * a false positive only costs one extraction, and a false negative just means
 * we do not descend into a mis-named archive. */
static bool search_name_looks_like_container(const char* name) {
    if (!name) return false;
    const char* dot = strrchr(name, '.');
    if (dot && is_extension_denied(dot)) return false;
    if (scan_all_files) return true;
    if (!dot) return false;
    return is_container_extension_allowed(dot);
}

static void search_build_container_path(char* output, size_t output_size,
                                        const char* parent_path, const char* name) {
    if (!output || output_size == 0) return;
    if (parent_path && parent_path[0] && name && name[0]) {
        snprintf(output, output_size, "%s\\%s", parent_path, name);
    } else if (name && name[0]) {
        snprintf(output, output_size, "%s", name);
    } else if (parent_path && parent_path[0]) {
        snprintf(output, output_size, "%s", parent_path);
    } else {
        output[0] = '\0';
    }
}

static void search_debug_report_opened_archive(const VfsNode* node,
                                               const char* display_name, int depth) {
    if (!search_debug || !node || !node->adapter || !node->adapter->format_name) return;

    printf("%*s%sArchive: %s%s%s - format: %s (built-in)\n",
           depth * 2, "", C_LBL_C, C_FIL, display_name ? display_name : "?", C_RST,
           node->adapter->format_name);
}

static size_t search_walk_buffer_internal(SearchContext* ctx, mem_buffer_t buf,
                                          const char* display_name,
                                          const char* container_path, int depth) {
    if (ctx->stop || interrupt_requested()) {
        ctx->stop = true;
        return 0;
    }
    if (depth > SEARCH_MAX_DEPTH) {
        if (search_debug) {
            fprintf(stderr, "%*sMax nesting depth (%d) reached at %s\n",
                    depth * 2, "", SEARCH_MAX_DEPTH, display_name ? display_name : "?");
        }
        return 0;
    }

    VfsNode* node = vfs_open(buf, display_name);
    if (!node) {
#ifdef __linux__
        if (depth == 0) {
            fprintf(stderr, "Unsupported or unreadable search input: %s\n", display_name ? display_name : "?");
            ctx->error_code = ERRORLEVEL_READ_ERROR;
        }
#endif
        if (search_debug) {
            printf("%*sSkipped: %s (not a supported or readable archive)\n",
                   depth * 2, "", display_name ? display_name : "?");
        }
        return 0;
    }

    search_debug_report_opened_archive(node, display_name, depth);

    size_t found = 0;

    /* Node-level matches that apply to the container itself. */
    found += search_match_disk_name(ctx, node, container_path);
    found += search_match_sectors(ctx, node, container_path);

    VfsEntryList entries;
    vfs_entry_list_init(&entries);
    if (vfs_list(node, &entries) != FN_OK) {
        vfs_entry_list_free(&entries);
        vfs_close(node);
        ctx->matches += found;
        return found;
    }

    for (size_t i = 0; i < entries.size && !ctx->stop && !interrupt_requested(); i++) {
        VfsEntry*   entry = &entries.array[i];
        const char* entry_path = entry->path[0] ? entry->path : entry->name;

        /* 1. Metadata match (never reads content). */
        size_t entry_matches = search_match_metadata(ctx, entry, container_path);
        found += entry_matches;

        /* 2. Content: read once, reuse for content-match AND nested recursion.
         * We only pay the read when we actually need it: either the active mode
         * reads content (and the name filter passes), or the entry's name looks
         * like a nested container worth descending into. A plain name/size
         * search over a tree of plain files therefore reads NO payloads. */
        bool need_content = search_needs_entry_content(ctx, entry);
        bool skip_small_optical_image =
            entry->kind == VFS_ENTRY_FILE && !scan_all_files &&
            is_small_optical_image_file(entry_path, entry->size);
        bool could_be_container =
            entry->kind == VFS_ENTRY_FILE && entry->size > 0 &&
            !is_extension_denied(entry_path) &&
            !skip_small_optical_image &&
            (scan_all_files || search_name_looks_like_container(entry_path));

        if (skip_small_optical_image && search_debug) {
            printf("%*sSkipped: %s (potential CD image is smaller than 1 MiB)\n",
                   (depth + 1) * 2, "", entry_path);
        }

        if (need_content || could_be_container || (ctx->params->collect_files && entry_matches > 0)) {
            mem_buffer_t content = vfs_read_entry(node, entry);
            if (content.data) {
                if (need_content) {
                    size_t content_matches = search_match_content(ctx, entry, content, container_path);
                    entry_matches += content_matches;
                    found += content_matches;
                }
                if (ctx->params->collect_files && entry_matches > 0) {
                    search_collect_buffer(ctx,
                                          ctx->params->collect_files_dir,
                                          entry->path[0] ? entry->path : entry->name,
                                          content,
                                          false);
                }
                /* 3. Recurse if the content is itself a container. Probe first
                 * so we don't pay an open() for plain files. */
                if (!ctx->stop && vfs_probe(mem_buffer_borrow(content.data, content.size), entry_path)) {
                    char child_path[MAX_PATH_LENGTH];
                    search_build_container_path(child_path, sizeof(child_path), container_path, entry_path);
                    found += search_walk_buffer_internal(ctx, content, entry_path, child_path, depth + 1);
                }
                mem_buffer_free(&content);
            }
        }

        if (ctx->params->first_match && found > 0) {
            ctx->stop = true;
        }
    }

    if (interrupt_requested()) ctx->stop = true;

    if (ctx->params->collect_adfs && found > 0) {
        search_collect_adf(ctx, display_name, node);
    }
    vfs_entry_list_free(&entries);
    vfs_close(node);
    ctx->matches += found;
    return found;
}

size_t search_walk_buffer(SearchContext* ctx, mem_buffer_t buf, const char* display_name, int depth) {
    return search_walk_buffer_internal(ctx, buf, display_name, display_name, depth);
}

typedef struct
{
    SearchContext* ctx;
    size_t         matches;
} StreamedArchiveSearch;

static ArchiveFileExtractionMode search_streamed_archive_mode(char* archive_path, char* file_name, size_t file_size) {
    (void)archive_path;
    (void)file_name;
    return file_size > 0 ? EXTRACTION_FILE_CONTENT_NO_RECURSE : EXTRACTION_SKIP;
}

static void search_streamed_archive_entry(void* context, const char* archive_path,
                                          const char* file_name, const mem_buffer_t* buffer,
                                          int depth) {
    StreamedArchiveSearch* search = context;
    char                   display_name[MAX_PATH_LENGTH + 1];
    const char*            name = file_name;
    bool                   is_adf;
    size_t                 matches;

    if (!search || !search->ctx || !buffer || !buffer->data || buffer->size == 0 || interrupt_requested()) {
        if (search && search->ctx) search->ctx->stop = true;
        return;
    }
    is_adf = file_name && ends_with_case_insensitive(file_name, ".adf");
    if (archive_path && file_name &&
        join_path(display_name, sizeof(display_name), archive_path, file_name, '\\')) {
        name = display_name;
    }
    matches = search_walk_buffer(search->ctx, *buffer, name, depth + 1);
    search->matches += matches;

    if (is_adf && search->ctx->stats) {
        search->ctx->stats->adf_files_processed++;
        search->ctx->stats->adf_files_processed_size += buffer->size;
        display_progress_line(archive_path ? archive_path : "", file_name, search->ctx->stats);
    }
}

size_t search_walk_path(SearchContext* ctx, const char* path, const char* display_name, int depth) {
    if (interrupt_requested()) {
        ctx->stop = true;
        return 0;
    }

    uint64_t file_size = get_file_size(path);
    if (file_size == 0) {
#ifdef __linux__
        ctx->error_code = ERRORLEVEL_READ_ERROR;
        fprintf(stderr, "Empty or unreadable search input: %s\n", path);
#else
        if (search_debug) fprintf(stderr, "Cannot determine size of %s\n", path);
#endif
        return 0;
    }

    if (file_size >= FILE_STREAMING_THRESHOLD_BYTES) {
#ifndef __linux__
        if (search_path_uses_streaming_archive(ctx, path, file_size)) {
            StreamedArchiveSearch search = {.ctx = ctx, .matches = 0};
            int                   result = ProcessArchiveFile(path, search_streamed_archive_entry, &search,
                                                              search_streamed_archive_mode, ctx->stats, depth);
            if (interrupt_requested()) {
                ctx->stop = true;
                return search.matches;
            }
            if (result != 0 && search_debug) {
                fprintf(stderr, "Cannot process large archive %s\n", path);
            }
            return search.matches;
        }
#else
        fprintf(stderr, "Cannot search %s: too large for the native in-memory adapters.\n", path);
        ctx->error_code = ERRORLEVEL_READ_ERROR;
#endif
        if (search_debug) {
            fprintf(stderr, "Skipped: %s (large file is not a streamable archive)\n", path);
        }
        return 0;
    }

    FILE* f = fopen(path, "rb");
    if (!f) {
#ifdef __linux__
        ctx->error_code = ERRORLEVEL_READ_ERROR;
        perror(path);
#else
        if (search_debug) fprintf(stderr, "Cannot open %s\n", path);
#endif
        return 0;
    }

    mem_buffer_t buf = mem_buffer_alloc((size_t)file_size);
    if (!buf.data) {
#ifdef __linux__
        ctx->error_code = ERRORLEVEL_READ_ERROR;
        fprintf(stderr, "Cannot allocate input buffer: %s\n", path);
#endif
        fclose(f);
        return 0;
    }
    size_t read = fread(buf.data, 1, (size_t)file_size, f);
    fclose(f);
    if (read != (size_t)file_size) {
#ifdef __linux__
        ctx->error_code = ERRORLEVEL_READ_ERROR;
        fprintf(stderr, "Short read: %s\n", path);
#endif
        mem_buffer_free(&buf);
        return 0;
    }
    buf.size = read;

    size_t found = search_walk_buffer(ctx, buf, display_name ? display_name : path, depth);
    mem_buffer_free(&buf);
    return found;
}
