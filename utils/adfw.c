#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "adf_operations.h"  // Assuming this header contains necessary ADF operations
#include "logs.h"
#include "hashes/crc32.h"  // Assuming this header contains CRC32 functions
#include "hashes/crc16.h"  // Assuming this header contains CRC16 functions
#include "hashes/md5.h"
#include "constants.h"
#include "color.h"  // Assuming this header contains color definitions
#include "utils.h"  // Assuming this header contains utility functions
#include "utils-file.h"
#include "globals.h"          // Assuming this header contains global variables and definitions
#include "blocks.h"           // Assuming this header contains block definitions
#include "entities/vector.h"  // For string_vector_t
#include "entities/adf_checksum_managers.h"
#include "entities/tracks_flat_index.h"  // For track_hashmap_t
#include "adf_checksums.h"
#include "dir_traversal.h"  // For FileIterator
#include "print.h"
#include "adfw.h"
#include "tosec.h"

#define ADFW_CANDIDATE_DISPLAY_LIMIT 25
const char             *cache_magic_string = "ADF-Surgeon database cache file - Polish Amiga Floppy Preservation Group 2026";
const char             *cache_file_version = "__v1";
static string_vector_t *filenames;
AdfCRC32Manager        *adf_chksums;
DoscopyCRC32Manager    *doscopy_chksums;
BamcopyCRC32Manager    *bamcopy_chksums;

// Entry struct with integer checksums
typedef struct
{
    vector_t tracks_crc16;    // CRC16 values for tracks (160 tracks max)
    uint32_t crc32_full_adf;  // CRC32 of full adf file
    uint32_t crc32_doscopy;   // CRC32 of ADF (DosCopy)
    uint32_t crc32_bam;       // CRC32 of ADF (unused sectors in BAM cleared)
    char     filename[256];   // file name
} Entry;

typedef enum
{
    ADFW_MATCH_BY_CRC32,
    ADFW_MATCH_BY_DOSCOPY,
    ADFW_MATCH_BY_BAMCOPY,
    ADFW_MATCH_BY_TRACKS
} AdfwMatchMethod;

typedef struct
{
    uint32_t        entry_index;
    size_t          matched_tracks;
    size_t          total_tracks;
    AdfwMatchMethod method;
} AdfwMatch;

static char adfw_sort_rootblock_key[256] = {0};

static void adfw_build_label_key(const char *label, char *output, size_t output_size) {
    size_t output_index = 0;

    if (output_size == 0) return;

    for (size_t index = 0; label && label[index] != '\0'; index++) {
        unsigned char character = (unsigned char)label[index];
        if (isalnum(character) && output_index + 1 < output_size) {
            output[output_index++] = (char)tolower(character);
        }
    }
    output[output_index] = '\0';
}

static bool adfw_name_matches_rootblock(const char *name) {
    char candidate_key[256];

    if (adfw_sort_rootblock_key[0] == '\0') return false;

    adfw_build_label_key(name, candidate_key, sizeof(candidate_key));
    if (candidate_key[0] == '\0') return false;

    return strstr(candidate_key, adfw_sort_rootblock_key) != NULL ||
           strstr(adfw_sort_rootblock_key, candidate_key) != NULL;
}

static int adfw_label_specificity_score(const char *name) {
    int score = (int)strlen(name);

    for (const char *character = name; *character != '\0'; character++) {
        if (*character == '(' || *character == '[') {
            score += 8;
        } else if (*character == ' ') {
            score++;
        }
    }
    return score;
}

static int adfw_match_qsort_cmp(const void *left, const void *right) {
    const AdfwMatch *left_match = (const AdfwMatch *)left;
    const AdfwMatch *right_match = (const AdfwMatch *)right;
    const char      *left_name = left_match->entry_index < filenames->size ? filenames->data[left_match->entry_index] : "";
    const char      *right_name = right_match->entry_index < filenames->size ? filenames->data[right_match->entry_index] : "";
    size_t           left_ratio = left_match->matched_tracks * right_match->total_tracks;
    size_t           right_ratio = right_match->matched_tracks * left_match->total_tracks;

    if (left_ratio != right_ratio) return left_ratio > right_ratio ? -1 : 1;
    if (left_match->matched_tracks != right_match->matched_tracks) {
        return left_match->matched_tracks > right_match->matched_tracks ? -1 : 1;
    }

    bool left_matches_rootblock = adfw_name_matches_rootblock(left_name);
    bool right_matches_rootblock = adfw_name_matches_rootblock(right_name);
    if (left_matches_rootblock != right_matches_rootblock) return left_matches_rootblock ? -1 : 1;

    int left_specificity = adfw_label_specificity_score(left_name);
    int right_specificity = adfw_label_specificity_score(right_name);
    if (left_specificity != right_specificity) return left_specificity > right_specificity ? -1 : 1;

    return strcasecmp(left_name, right_name);
}

static bool adfw_is_descriptive_name(const char *name) {
    for (const char *character = name; character && *character != '\0'; character++) {
        if (character[0] == '(' && (character[1] == '1' || character[1] == '2') &&
            isdigit((unsigned char)character[2]) && isdigit((unsigned char)character[3])) {
            return true;
        }
    }
    return false;
}

static bool adfw_is_catalog_disk_name(const char *name) {
    return !adfw_is_descriptive_name(name) && strstr(name, "(Disk ") != NULL;
}

static AdfwMatch adfw_select_preferred_match(struct_vector_t *matches, const char *rootblock_label) {
    AdfwMatch selected = {0};

    if (!matches || struct_vector_size(matches) == 0) return selected;

    adfw_build_label_key(rootblock_label, adfw_sort_rootblock_key, sizeof(adfw_sort_rootblock_key));
    struct_vector_sort(matches, adfw_match_qsort_cmp);

    const AdfwMatch *best_match = (const AdfwMatch *)struct_vector_get(matches, 0);
    selected = *best_match;
    const char *best_name = best_match->entry_index < filenames->size ? filenames->data[best_match->entry_index] : "";

    if (!adfw_is_catalog_disk_name(best_name)) {
        for (size_t index = 0; index < struct_vector_size(matches); index++) {
            const AdfwMatch *candidate = (const AdfwMatch *)struct_vector_get(matches, index);
            const char      *candidate_name = candidate->entry_index < filenames->size ? filenames->data[candidate->entry_index] : "";
            double           best_ratio = (double)best_match->matched_tracks / best_match->total_tracks;
            double           candidate_ratio = (double)candidate->matched_tracks / candidate->total_tracks;
            if (best_ratio - candidate_ratio <= 0.15 &&
                adfw_is_descriptive_name(candidate_name)) {
                selected = *candidate;
                break;
            }
        }
    }

    return selected;
}

static bool adfw_find_exact_match(const AdfCrcSet *crcs, size_t total_tracks, const char *rootblock_label,
                                  AdfwMatch *match) {
    CRC32Manager   *managers[] = {adf_chksums, doscopy_chksums, bamcopy_chksums};
    uint32_t        checksums[] = {crcs->adf_crc32, crcs->doscopy_crc32, crcs->bamcopy_crc32};
    AdfwMatchMethod methods[] = {ADFW_MATCH_BY_CRC32, ADFW_MATCH_BY_DOSCOPY, ADFW_MATCH_BY_BAMCOPY};

    for (size_t manager_index = 0; manager_index < sizeof(managers) / sizeof(managers[0]); manager_index++) {
        uint32_t *adf_ids = NULL;
        size_t    count = 0;
        // DOSCopy/BAMCopy return zero when the required filesystem data is unavailable.
        if (manager_index != 0 && checksums[manager_index] == 0) continue;
        if (crc32_lookup_adf_ids(managers[manager_index], checksums[manager_index], &adf_ids, &count) != 0 || count == 0) {
            continue;
        }

        struct_vector_t *matches = struct_vector_create(sizeof(AdfwMatch));
        if (!matches) return false;

        for (size_t index = 0; index < count; index++) {
            if (adf_ids[index] < filenames->size) {
                AdfwMatch candidate = {
                  .entry_index = adf_ids[index],
                  .matched_tracks = total_tracks,
                  .total_tracks = total_tracks,
                  .method = methods[manager_index]};
                struct_vector_push(matches, &candidate);
            }
        }

        if (struct_vector_size(matches) > 0) {
            *match = adfw_select_preferred_match(matches, rootblock_label);
            struct_vector_destroy(matches);
            return true;
        }

        struct_vector_destroy(matches);
    }

    return false;
}

// Global variables for database (parsed only once)
static size_t        entry_index = 0;
static TrackManager *track_manager;

static bool db_loaded = false;

// Optimized parse function that works directly with memory-mapped data (no null termination required)
Entry parse_entry_from_memory(const char *line, size_t line_len) {
    Entry e = {0};

    // Initialize vectors with pre-allocation for typical track count (160)
    vector_init_with_size(&e.tracks_crc16, 160);
    e.filename[0] = '\0';

    // Fast field parsing without copying the entire line
    const char *field_starts[6];
    size_t      field_lengths[6];
    int         field_count = 0;

    // Find field boundaries
    const char *start = line;
    const char *end = line + line_len;
    const char *p = line;

    while (p < end && field_count < 6) {
        if (*p == ';') {
            field_starts[field_count] = start;
            field_lengths[field_count] = p - start;
            field_count++;
            start = p + 1;
        }
        p++;
    }

    // Handle last field (no trailing semicolon)
    if (field_count < 6 && start < end) {
        field_starts[field_count] = start;
        field_lengths[field_count] = end - start;
        field_count++;
    }

    if (field_count < 5 || field_lengths[1] < 24 || !field_lengths[4]) return e;
    for (size_t i = 0; i < 24; ++i) {
        if (!isxdigit((unsigned char)field_starts[1][i])) return e;
    }

    // fields[0]: CRC16/SUM16 block (long hex string)
    if (field_count > 0 && field_lengths[0] > 0) {
        const char *hex_data = field_starts[0];
        size_t      hex_len = field_lengths[0];
        size_t      pos = 0;
        int         track_count = 0;

        // Each CRC16 value is 4 hex characters
        int total_position = 0;  // Absolute position in the sequence
        while (pos + 4 <= hex_len) {
            uint16_t crc_value = fast_parse_crc16(hex_data + pos);

            // Determine if this should be a track or cylinder CRC based on absolute position
            int position_in_group = total_position % 3;

            if (position_in_group < 2)  // Positions 0 and 1 in each group of 3 are tracks
            {
                vector_push(&e.tracks_crc16, crc_value);
                track_count++;
            }

            pos += 4;
            total_position++;

            // Safety limits: max 160 tracks
            if (track_count >= 160)
                break;
        }
    }

    // Parse CRC32s. The remaining CRC16 values are not used for identification.
    if (field_count > 1 && field_lengths[1] >= 24) {  // 3 CRC32 values
        const char *p = field_starts[1];

        // Optimized parsing without temporary buffer copies
        // CRC32 fields (8 hex chars each)
        e.crc32_full_adf = fast_parse_crc32(p);
        p += 8;
        e.crc32_doscopy = fast_parse_crc32(p);
        p += 8;
        e.crc32_bam = fast_parse_crc32(p);
    }

    // Filename - copy only the needed portion
    if (field_count > 4 && field_lengths[4] > 0) {
        size_t copy_len = field_lengths[4];
        if (copy_len >= sizeof(e.filename)) {
            copy_len = sizeof(e.filename) - 1;
        }
        memcpy(e.filename, field_starts[4], copy_len);
        e.filename[copy_len] = '\0';
        trim(e.filename);
    }

    return e;
}

static bool process_database_file_mmap(const char *path);

static bool traverse_directory(const char *directory) {
    char *extensions[] = {".db"};
    string_vector_t allowed = {.data = extensions, .size = 1, .capacity = 1};
    FileIterator iter;
    if (!init_iterator(&iter, directory, 0, &allowed)) return false;

    char path[_MAX_PATH], name[_MAX_PATH];
    bool ok = true;
    while (get_next_file(&iter, path, name)) {
        const char *ext = strrchr(name, '.');
        if (!ext || strcasecmp(ext, ".db")) continue;
#ifdef _WIN32
        if (!join_path(path, sizeof(path), directory, name, '\\')) {
            ok = false;
            continue;
        }
#endif
        if (!process_database_file_mmap(path)) ok = false;
    }
#ifdef __linux__
    if (iter.error) ok = false;
#endif
    free_iterator(&iter);
    return ok;
}

// Process a single database entry and update all data structures
static void process_database_entry(const Entry *e, size_t entry_index) {
    // Insert CRC32 -> index mapping
    adf_crc32_entry_add(adf_chksums, e->crc32_full_adf, entry_index);
    // Insert DosCopy CRC32 -> index mapping
    doscopy_crc32_entry_add(doscopy_chksums, e->crc32_doscopy, entry_index);
    // Insert BAMCopy CRC32 -> index mapping
    bamcopy_crc32_entry_add(bamcopy_chksums, e->crc32_bam, entry_index);
    // Insert index -> filename mapping
    string_vector_push(filenames, e->filename);
    // Insert all tracks to track manager
    for (size_t i = 0; i < e->tracks_crc16.size; ++i) {
        track_entry_add(track_manager, (uint16_t)i, (uint16_t)e->tracks_crc16.data[i], entry_index);
    }
}

static bool process_database_file_mmap(const char *filePath) {
    const char *data;
    size_t fileSize;
#ifdef _WIN32
    HANDLE file = CreateFileA(filePath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || (uint64_t)size.QuadPart > SIZE_MAX) {
        CloseHandle(file);
        return false;
    }
    fileSize = (size_t)size.QuadPart;
    HANDLE mapping = fileSize ? CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    CloseHandle(file);
    if (!mapping) return fileSize == 0;
    data = (const char *)MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, fileSize);
    CloseHandle(mapping);
    if (!data) return false;
#else
    int fd = open(filePath, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (uintmax_t)st.st_size > SIZE_MAX) {
        close(fd);
        return false;
    }
    fileSize = (size_t)st.st_size;
    data = fileSize ? mmap(NULL, fileSize, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
    close(fd);
    if (data == MAP_FAILED) return fileSize == 0;
#endif
    ExecutionTimer *timer = timer_start_print_debug("  Loading %s (memory-mapped)...", get_last_path_component(filePath));
    const char *ptr = data;
    const char *end = data + fileSize;
    size_t      line_count = 0;

    while (ptr < end) {
        // Find end of current line
        const char *line_end = ptr;
        while (line_end < end && *line_end != '\n' && *line_end != '\r') {
            line_end++;
        }

        // Calculate line length
        size_t line_len = line_end - ptr;

        // Skip empty lines and header line (first line)
        if (line_len > 0 && *ptr != '\n' && *ptr != '\r' && line_count > 0) {
            // Process line directly from memory without copying
            Entry e = parse_entry_from_memory(ptr, line_len);

            if (e.filename[0]) process_database_entry(&e, entry_index++);
            vector_cleanup(&e.tracks_crc16);
        }

        ++line_count;

        // Move to next line
        ptr = line_end;
        // Skip line terminators
        while (ptr < end && (*ptr == '\n' || *ptr == '\r')) {
            ptr++;
        }
    }

    timer_stop_print_time_only(timer);

#ifdef _WIN32
    UnmapViewOfFile(data);
#else
    munmap((void *)data, fileSize);
#endif
    return true;
}

// Comparison function for sorting string pointers
static int string_compare(const void *a, const void *b) {
    const char *str_a = *(const char **)a;
    const char *str_b = *(const char **)b;
    return strcmp(str_a, str_b);
}

void update_cache_hash(const char *filePathAndSize, MD5Context *context) {
    // Update the MD5 of the combined (filename + size + timestamp) string using md5Update function
    md5Update(context, (uint8_t *)filePathAndSize, strlen(filePathAndSize));
}

MD5Context calculate_cache_hash(const char *dbDirPath) {
    MD5Context ctx;
    md5Init(&ctx);

    // Set up file iterator for *.db files
    string_vector_t allowed_extensions = {0};
    string_vector_init(&allowed_extensions, 1);
    string_vector_push(&allowed_extensions, ".db");

    FileIterator iter;
    if (!init_iterator(&iter, dbDirPath, 0, &allowed_extensions)) {
        string_vector_cleanup(&allowed_extensions);
        md5Finalize(&ctx);
        return ctx;
    }

    // Collect all database files into a string vector first
    string_vector_t *file_list = string_vector_create(16);
    if (!file_list) {
        free_iterator(&iter);
        string_vector_cleanup(&allowed_extensions);
        md5Finalize(&ctx);
        return ctx;
    }

    char   file_path[_MAX_PATH];
    char   file_name[_MAX_PATH];
    char   timestamp[32];
    size_t file_size;

    // Collect all *.db files with their sizes
    while (get_next_file_with_size_and_date(&iter, file_path, file_name, &file_size, timestamp)) {
        // Create combined string: filepath + "|" + filesize + "|" + timestamp
        char combined[_MAX_PATH + 64];
        snprintf(combined, sizeof(combined), "%s|%zu|%s", file_name, file_size, timestamp);
        string_vector_push(file_list, combined);
    }

    // Clean up iterator
    free_iterator(&iter);
    string_vector_cleanup(&allowed_extensions);

    // Sort the file list to ensure consistent ordering
    if (file_list->size > 1) {
        qsort(file_list->data, file_list->size, sizeof(char *), string_compare);
    }

    // Now calculate hash from the sorted list
    for (size_t i = 0; i < file_list->size; i++) {
        // printf("%s\n", file_list->data[i]);
        update_cache_hash(file_list->data[i], &ctx);
    }

    // Cleanup
    string_vector_destroy(file_list);

    md5Finalize(&ctx);
    return ctx;
}

void save_database_cache(const char *cachePath, const char *dbDirPath, MD5Context *ctx) {
    FILE *f = fopen(cachePath, "wb");
    if (!f) {
        perror("Error opening database cache for writing");
        return;
    }

    // save file magic string
    fwrite(cache_magic_string, sizeof(char), strlen(cache_magic_string), f);

    // save cache file version
    fwrite(cache_file_version, sizeof(char), strlen(cache_file_version), f);

    // save ctx.digest (16 bytes) first
    fwrite(ctx->digest, sizeof(uint8_t), 16, f);

    int bytes_written = 0;

    bytes_written += adf_crc32_index_serialize(adf_chksums, f);
    bytes_written += doscopy_crc32_index_serialize(doscopy_chksums, f);
    bytes_written += bamcopy_crc32_index_serialize(bamcopy_chksums, f);
    bytes_written += track_manager_serialize(track_manager, f);
    bytes_written += string_vector_serialize_front_coded(filenames, f);

    if (debug) {
        printf("Database cache size: %s\n", format_size(bytes_written));
    }

    fclose(f);
}

bool load_database_cache(const char *cachePath, const MD5Context *ctx) {
    FILE *f = fopen(cachePath, "rb");
    if (!f) {
        perror("Error opening database cache");
        return false;
    }

    // Validate the cache identity before trusting it in cache-only deployments.
    size_t magic_length = strlen(cache_magic_string);
    char   magic[128] = {0};
    if (magic_length >= sizeof(magic) ||
        fread(magic, sizeof(char), magic_length, f) != magic_length ||
        memcmp(magic, cache_magic_string, magic_length) != 0) {
        log_message(LOG_WARNING, "Database cache magic mismatch\n");
        fclose(f);
        return false;
    }

    // Read cache file version char cache_file_version[4]
    char   version[4] = {0};
    size_t version_length = strlen(cache_file_version);
    if (fread(version, sizeof(char), version_length, f) != version_length ||
        memcmp(version, cache_file_version, version_length) != 0) {
        log_message(LOG_WARNING, "Database cache version mismatch\n");
        fclose(f);
        return false;
    }

    // The source fingerprint can only be checked when the source database is
    // installed. A valid cache remains usable as a standalone distribution.
    uint8_t md5_buffer[16];
    if (fread(md5_buffer, sizeof(uint8_t), 16, f) != 16) {
        log_message(LOG_WARNING, "Database cache header is truncated\n");
        fclose(f);
        return false;
    }
    if (ctx && memcmp(md5_buffer, ctx->digest, 16) != 0) {
        log_message(LOG_WARNING, "Database cache MD5 mismatch\n");
        fclose(f);
        return false;
    }

    // Load the cached data into the global maps
    bool valid = adf_crc32_index_deserialize(adf_chksums, f) == 0 &&
                 doscopy_crc32_index_deserialize(doscopy_chksums, f) == 0 &&
                 bamcopy_crc32_index_deserialize(bamcopy_chksums, f) == 0 &&
                 track_manager_deserialize(track_manager, f) == 0;
    if (valid) {
        string_vector_deserialize_front_coded(filenames, f);
        valid = !ferror(f) && !feof(f) && filenames->size > 0 &&
                filenames->size == adf_chksums->index->num_entries;
        if (valid) entry_index = filenames->size;
        else string_vector_cleanup(filenames);
    }
    fclose(f);
    return valid;
}

// Helper function to build an index and display progress
static int build_checksum_index(const char *index_name, CRC32Manager *manager) {
    ExecutionTimer *timer = timer_start_print_debug("Building index of %s...", index_name);

    if (build_crc32_index_radix(manager) != 0) {
        printf("Failed to build %s index\n", index_name);
        timer_stop(timer);
        return 1;
    }

    timer_stop_print_time_only(timer);

    return 0;
}

// Function to load the database (called only once)
static bool load_database(int use_cache, int rebuild_cache) {
    if (db_loaded) {
        return true;
    }

    // ADF-W fingerprints are parsed through fast_parse_crc16/32, whose lookup
    // table must also be initialized for non-identify callers such as --list-db.
    init_hex_lookup();

    // Get the current executable's directory
    char       db_dir_path[_MAX_PATH];
    char       db_cache_path[_MAX_PATH];
    MD5Context ctx;
    const char *exe_dir = get_exe_directory();
#ifdef _WIN32
    const char separator = '\\';
#else
    const char separator = '/';
    // The binary cache uses native size_t and is not a portable interchange format.
    use_cache = 0;
#endif
    char databases[_MAX_PATH];
    if (!join_path(databases, sizeof(databases), exe_dir, "databases", separator) ||
        !join_path(db_dir_path, sizeof(db_dir_path), databases, "ADF-W", separator) ||
        !join_path(db_cache_path, sizeof(db_cache_path), databases, "adfw.cache", separator)) return false;

    adf_chksums = adf_crc32_manager_create();
    doscopy_chksums = doscopy_crc32_manager_create();
    bamcopy_chksums = bamcopy_crc32_manager_create();

    filenames = string_vector_create(4);
    track_manager = track_manager_create();

    ExecutionTimer *timer_db_loading = timer_start_print("Loading ADF-W database...\n");
    if (!adf_chksums || !doscopy_chksums || !bamcopy_chksums || !filenames || !track_manager) goto failed;

    if (use_cache) {
        const MD5Context *source_hash = NULL;
        if (is_file_or_directory(db_dir_path) == IS_PATH_DIR) {
            ExecutionTimer *timer_cache_hash = timer_start_print_debug("Calculating database cache hash...");
            ctx = calculate_cache_hash(db_dir_path);
            source_hash = &ctx;
            timer_stop_print_time_only(timer_cache_hash);
        }

        if (file_exists(db_cache_path) && !rebuild_cache) {
            // prepare structures to load into
            if (!filenames) {
                log_message(LOG_WARNING, "Failed to allocate structures for cache loading\n");
            } else if (!load_database_cache(db_cache_path, source_hash)) {
                log_message(LOG_WARNING, "Failed to load database cache from %s\n", db_cache_path);
            } else {
                db_loaded = true;
                timer_stop_print(timer_db_loading, "Database cache loaded");
                if (show_verbose_messages) {
                    printf("Loaded %s%zu%s entries from cache\n", C_GOOD, filenames->size, C_RST);
                }
            }
        }
    }

    if (!db_loaded) {
        ExecutionTimer *timer_db_parsing = timer_start_print_debug("Parsing ADF-W database files...\n");
        bool parsed = traverse_directory(db_dir_path);
        timer_stop_print(timer_db_parsing, "Parsed ADF-W database files");
        if (!parsed || entry_index == 0) goto failed;

        // Build sorted index for fast lookups
        if (build_checksum_index("ADF CRC32", adf_chksums) ||
            build_checksum_index("DOSCopy CRC32", doscopy_chksums) ||
            build_checksum_index("BAMCopy CRC32", bamcopy_chksums)) goto failed;

        ExecutionTimer *timer_adf_tracks = timer_start_print_debug("Building index of tracks CRC16...");
        int track_result = build_track_index_radix(track_manager);
        timer_stop_print_time_only(timer_adf_tracks);
        if (track_result != 0) goto failed;
        db_loaded = true;

        timer_stop_print(timer_db_loading, "Loaded ADF-W database");

        if (show_verbose_messages) {
            printf("Loaded %s%zu%s entries from database\n", C_GOOD, filenames->size, C_RST);
        }
        if (use_cache) {
            // Save the database cache for future use
            save_database_cache(db_cache_path, db_dir_path, &ctx);
            if (debug) {
                printf("Database cache saved to %s\n", db_cache_path);
            }
        }
    }

    return db_loaded;

failed:
    timer_stop(timer_db_loading);
    free_adfw_database();
    return false;
}

static struct_vector_t *adfw_find_similarity_matches(ADF_File *adf, const char *rootblock_label,
                                                     const bool ignored_tracks[160]) {
    struct_vector_t *matches = struct_vector_create(sizeof(AdfwMatch));
    if (!matches || !adf || !adf->data || !filenames) return matches;

    size_t max_tracks = adf->original_num_sectors / SECTORS_PER_TRACK;
    if (max_tracks > 160) max_tracks = 160;
    if (max_tracks == 0) return matches;

    size_t ignored_track_count = 0;
    size_t ignored_cylinder_count = 0;
    bool   ignored_cylinders[80] = {0};
    for (size_t track_index = 0; track_index < max_tracks; track_index++) {
        if (ignored_tracks && ignored_tracks[track_index]) {
            ignored_track_count++;
            size_t cylinder = track_index / 2;
            if (!ignored_cylinders[cylinder]) {
                ignored_cylinders[cylinder] = true;
                ignored_cylinder_count++;
            }
        }
    }
    if (ignored_track_count == max_tracks) return matches;
    size_t cylinder_credit = ignored_track_count - ignored_cylinder_count;

    uint16_t track_crcs[160] = {0};
    bool    *candidate_exists = calloc(filenames->size, sizeof(bool));
    size_t  *matched_track_counts = calloc(filenames->size, sizeof(size_t));
    if (!candidate_exists || !matched_track_counts) {
        free(candidate_exists);
        free(matched_track_counts);
        return matches;
    }

    adf_align_data(adf);
    for (size_t track_index = 0; track_index < max_tracks; track_index++) {
        if (ignored_tracks && ignored_tracks[track_index]) continue;
        size_t track_offset = track_index * TRACK_SIZE;
        if (track_offset + TRACK_SIZE <= adf->filesize) {
            track_crcs[track_index] = calculate_crc16(mem_buffer_borrow(adf->data + track_offset, TRACK_SIZE), 1);
        }
    }

    for (size_t track_index = 0; track_index < max_tracks; track_index++) {
        if (ignored_tracks && ignored_tracks[track_index]) continue;
        uint32_t *adf_ids = NULL;
        size_t    count = 0;
        if (track_crcs[track_index] == 0 ||
            track_lookup_adf_ids(track_manager, (uint16_t)track_index, track_crcs[track_index], &adf_ids, &count) != 0) {
            continue;
        }
        for (size_t index = 0; index < count; index++) {
            if (adf_ids[index] < filenames->size) candidate_exists[adf_ids[index]] = true;
        }
    }

    for (size_t track_index = 0; track_index < max_tracks; track_index++) {
        if (ignored_tracks && ignored_tracks[track_index]) continue;
        uint32_t *adf_ids = NULL;
        size_t    count = 0;
        if (track_lookup_adf_ids(track_manager, (uint16_t)track_index, track_crcs[track_index], &adf_ids, &count) != 0) {
            continue;
        }
        for (size_t index = 0; index < count; index++) {
            if (adf_ids[index] < filenames->size && candidate_exists[adf_ids[index]]) {
                matched_track_counts[adf_ids[index]]++;
            }
        }
    }

    for (size_t entry = 0; entry < filenames->size; entry++) {
        size_t matched_track_count = matched_track_counts[entry] + cylinder_credit;
        double similarity_ratio = (double)matched_track_count / max_tracks;
        if (candidate_exists[entry] && similarity_ratio > 0.55) {
            AdfwMatch match = {
              .entry_index = (uint32_t)entry,
              .matched_tracks = matched_track_count,
              .total_tracks = max_tracks,
              .method = ADFW_MATCH_BY_TRACKS};
            struct_vector_push(matches, &match);
        }
    }

    adfw_build_label_key(rootblock_label, adfw_sort_rootblock_key, sizeof(adfw_sort_rootblock_key));
    struct_vector_sort(matches, adfw_match_qsort_cmp);
    free(candidate_exists);
    free(matched_track_counts);
    return matches;
}

static bool adfw_is_hash_tag(const char *text) {
    if (!text || text[0] != '[') return false;

    for (size_t index = 1; index < 9; index++) {
        if (text[index] == '\0' || !isxdigit((unsigned char)text[index])) return false;
    }
    return text[9] == ']';
}

static bool adfw_is_catalog_acronym(const char *word, size_t length) {
    static const char *const acronyms[] = {"adf", "aga", "cd", "cd32", "ecs", "hd", "ks", "ntsc", "ocs", "pal", "pd"};

    for (size_t index = 0; index < sizeof(acronyms) / sizeof(acronyms[0]); index++) {
        if (strlen(acronyms[index]) == length && strncasecmp(word, acronyms[index], length) == 0) {
            return true;
        }
    }
    return false;
}

static void adfw_format_catalog_words(char *label) {
    for (size_t index = 0; label[index] != '\0';) {
        if (!isalpha((unsigned char)label[index])) {
            index++;
            continue;
        }

        size_t word_start = index;
        while (isalpha((unsigned char)label[index])) index++;
        size_t word_length = index - word_start;

        if (adfw_is_catalog_acronym(label + word_start, word_length)) {
            for (size_t word_index = word_start; word_index < index; word_index++) {
                label[word_index] = (char)toupper((unsigned char)label[word_index]);
            }
        } else {
            label[word_start] = (char)toupper((unsigned char)label[word_start]);
            for (size_t word_index = word_start + 1; word_index < index; word_index++) {
                label[word_index] = (char)tolower((unsigned char)label[word_index]);
            }
        }
    }
}

static bool adfw_prefix_matches_name(const char *name, const char *prefix, size_t prefix_length) {
    return strncmp(name, prefix, prefix_length) == 0 && strncmp(name + prefix_length, " - ", 3) == 0;
}

static bool adfw_prefix_has_collection_word(const char *prefix, size_t prefix_length) {
    static const char *const collection_words[] = {
      "archive", "backup", "cd", "collection", "compilation", "coverdisk", "mag", "magazine", "pack", "part", "scene", "vol", "volume", "issue"};

    for (size_t index = 0; index < prefix_length;) {
        if (!isalnum((unsigned char)prefix[index])) {
            index++;
            continue;
        }

        size_t word_start = index;
        while (index < prefix_length && isalnum((unsigned char)prefix[index])) index++;
        size_t word_length = index - word_start;
        for (size_t word_index = 0; word_index < sizeof(collection_words) / sizeof(collection_words[0]); word_index++) {
            if (strlen(collection_words[word_index]) == word_length &&
                strncasecmp(prefix + word_start, collection_words[word_index], word_length) == 0) {
                return true;
            }
        }
    }
    return false;
}

static bool adfw_is_common_scene_prefix(const char *prefix, size_t prefix_length, bool single_segment) {
    const char *distinct_suffixes[5] = {0};
    size_t      distinct_suffix_count = 0;
    size_t      occurrence_count = 0;

    if (!filenames || prefix_length == 0) return false;

    for (size_t index = 0; index < filenames->size; index++) {
        const char *name = filenames->data[index];
        if (!adfw_prefix_matches_name(name, prefix, prefix_length)) continue;

        occurrence_count++;
        if (!single_segment && occurrence_count > 20) return true;

        const char *suffix = name + prefix_length + 3;
        bool        known_suffix = false;
        for (size_t suffix_index = 0; suffix_index < distinct_suffix_count; suffix_index++) {
            if (strcmp(distinct_suffixes[suffix_index], suffix) == 0) {
                known_suffix = true;
                break;
            }
        }
        if (!known_suffix && distinct_suffix_count < sizeof(distinct_suffixes) / sizeof(distinct_suffixes[0])) {
            distinct_suffixes[distinct_suffix_count++] = suffix;
        }
    }

    if (occurrence_count <= 20) return false;
    return adfw_prefix_has_collection_word(prefix, prefix_length) || distinct_suffix_count == 5;
}

static const char *adfw_strip_common_scene_prefix(const char *candidate) {
    size_t separators[16];
    size_t separator_count = 0;
    int    bracket_depth = 0;
    int    parenthesis_depth = 0;

    for (size_t index = 0; candidate[index] != '\0'; index++) {
        if (candidate[index] == '[') {
            bracket_depth++;
        } else if (candidate[index] == ']' && bracket_depth > 0) {
            bracket_depth--;
        } else if (candidate[index] == '(') {
            parenthesis_depth++;
        } else if (candidate[index] == ')' && parenthesis_depth > 0) {
            parenthesis_depth--;
        }

        if (bracket_depth == 0 && parenthesis_depth == 0 && strncmp(candidate + index, " - ", 3) == 0) {
            if (separator_count < sizeof(separators) / sizeof(separators[0])) {
                separators[separator_count++] = index;
            }
            index += 2;
        }
    }

    for (size_t index = separator_count; index > 0; index--) {
        size_t prefix_length = separators[index - 1];
        while (prefix_length > 0 && isspace((unsigned char)candidate[prefix_length - 1])) prefix_length--;
        if (adfw_is_common_scene_prefix(candidate, prefix_length, index == 1)) {
            return candidate + separators[index - 1] + 3;
        }
    }

    return candidate;
}

static void adfw_clean_candidate_name(const char *name, char *output, size_t output_size) {
    const char *candidate = name ? name : "unknown";
    bool        format_catalog_words = false;
    size_t      output_index = 0;

    while (isspace((unsigned char)*candidate)) candidate++;
    candidate = adfw_strip_common_scene_prefix(candidate);

    const char *numeric_prefix_end = candidate;
    while (isdigit((unsigned char)*numeric_prefix_end)) numeric_prefix_end++;
    if (numeric_prefix_end > candidate && strncmp(numeric_prefix_end, " - ", 3) == 0) {
        candidate = numeric_prefix_end + 3;
    } else if (numeric_prefix_end - candidate >= 2 &&
               (*numeric_prefix_end == '_' || *numeric_prefix_end == '-')) {
        while (*numeric_prefix_end == '_' || *numeric_prefix_end == '-') numeric_prefix_end++;
        while (isspace((unsigned char)*numeric_prefix_end)) numeric_prefix_end++;
        candidate = numeric_prefix_end;
        format_catalog_words = true;
    }

    for (size_t input_index = 0; candidate[input_index] != '\0' && output_index + 1 < output_size;) {
        if (adfw_is_hash_tag(candidate + input_index)) {
            while (output_index > 0 && isspace((unsigned char)output[output_index - 1])) output_index--;
            input_index += 10;
            continue;
        }

        unsigned char character = (unsigned char)candidate[input_index++];
        if (character == '_') {
            character = ' ';
            format_catalog_words = true;
        }
        if (isspace(character)) {
            if (output_index == 0 || output[output_index - 1] == ' ') continue;
            character = ' ';
        }
        output[output_index++] = (char)character;
    }
    output[output_index] = '\0';

    while (output_index > 0 && (output[output_index - 1] == ' ' || output[output_index - 1] == '-')) {
        output[--output_index] = '\0';
    }
    size_t start_index = 0;
    while (output[start_index] == ' ' || output[start_index] == '-') start_index++;
    if (start_index > 0) memmove(output, output + start_index, output_index - start_index + 1);

    if (format_catalog_words) adfw_format_catalog_words(output);
    if (output[0] == '\0') snprintf(output, output_size, "unknown");
}

static void adfw_append_label_tag(char *label, size_t label_size, const char *tag) {
    size_t      label_length = strlen(label);
    const char *separator = label_length > 0 && (label[label_length - 1] == ']' || label[label_length - 1] == ')') ? "" : " ";

    if (label_length < label_size) snprintf(label + label_length, label_size - label_length, "%s%s", separator, tag);
}

static bool adfw_label_contains(const char *label, const char *text) {
    size_t text_length = strlen(text);

    for (const char *character = label; *character != '\0'; character++) {
        if (strncasecmp(character, text, text_length) == 0) return true;
    }
    return false;
}

static void adfw_append_match_method_tag(const AdfwMatch *match, char *label, size_t label_size) {
    const char *method = NULL;

    if (match->method == ADFW_MATCH_BY_DOSCOPY) {
        method = "doscopy";
    } else if (match->method == ADFW_MATCH_BY_BAMCOPY) {
        method = "bamcopy";
    }

    if (!method || adfw_label_contains(label, method)) return;

    char tag[32];
    snprintf(tag, sizeof(tag), "[m %s]", method);
    adfw_append_label_tag(label, label_size, tag);
}

static size_t adfw_collect_bad_sectors(const ADF_File *adf, uint32_t bad_sector_numbers[15], bool ignored_tracks[160]) {
    size_t       bad_sector_count = 0;
    size_t       sector_count = adf->original_num_sectors;
    const size_t marker_length = strlen(BAD_SECTOR_PATTERN);

    if (sector_count > adf->filesize / SECTOR_SIZE) sector_count = adf->filesize / SECTOR_SIZE;
    memset(ignored_tracks, 0, 160 * sizeof(ignored_tracks[0]));

    for (size_t sector = 0; sector < sector_count; sector++) {
        mem_buffer_t sector_buffer = mem_buffer_borrow(adf->data + sector * SECTOR_SIZE, SECTOR_SIZE);
        if (adf_search_buffer_offset(&sector_buffer, (const uint8_t *)BAD_SECTOR_PATTERN, marker_length) < 0) {
            continue;
        }

        if (bad_sector_count < 15) bad_sector_numbers[bad_sector_count] = (uint32_t)sector;
        bad_sector_count++;
        size_t track = sector / SECTORS_PER_TRACK;
        if (track < 160) ignored_tracks[track] = true;
    }

    return bad_sector_count;
}

static void adfw_append_bad_sector_tag(char *label, size_t label_size, const uint32_t bad_sector_numbers[15], size_t bad_sector_count) {
    char   tag[128];
    size_t tag_length;

    if (bad_sector_count == 0) return;
    if (bad_sector_count > 15) {
        snprintf(tag, sizeof(tag), "[b %zu sectors]", bad_sector_count);
        adfw_append_label_tag(label, label_size, tag);
        return;
    }

    tag_length = (size_t)snprintf(tag, sizeof(tag), "[b ");
    bool first_range = true;
    for (size_t index = 0; index < bad_sector_count;) {
        uint32_t range_start = bad_sector_numbers[index];
        uint32_t range_end = range_start;
        while (index + 1 < bad_sector_count && bad_sector_numbers[index + 1] == range_end + 1) {
            range_end = bad_sector_numbers[++index];
        }
        tag_length += (size_t)snprintf(tag + tag_length, sizeof(tag) - tag_length, "%s%u", first_range ? "" : ",", range_start);
        first_range = false;
        if (range_end != range_start) {
            tag_length += (size_t)snprintf(tag + tag_length, sizeof(tag) - tag_length, "-%u", range_end);
        }
        index++;
    }
    snprintf(tag + tag_length, sizeof(tag) - tag_length, "]");
    adfw_append_label_tag(label, label_size, tag);
}

static void adfw_format_output_label(const AdfwMatch *match, char *output, size_t output_size) {
    const char *name = match->entry_index < filenames->size ? filenames->data[match->entry_index] : "unknown";
    double      similarity_ratio = (double)match->matched_tracks / match->total_tracks;
    char        label[_MAX_PATH];

    adfw_clean_candidate_name(name, label, sizeof(label));

    if (similarity_ratio >= 1.0) {
        snprintf(output, output_size, "%s", label);
        return;
    }

    snprintf(output, output_size, "%s", label);
    char tag[32];
    snprintf(tag, sizeof(tag), "[ADF-W %.1f%%]", similarity_ratio * 100.0);
    adfw_append_label_tag(output, output_size, tag);
}

static void adfw_rename_file(const ADF_File *adf, const char *output_label) {
    char        sanitized_label[_MAX_PATH];
    char        filename[_MAX_PATH];
    const char *current_name = get_last_path_component(adf->filename);

    sanitize_adf_output_label(output_label, sanitized_label, sizeof(sanitized_label));
    snprintf(filename, sizeof(filename), "%s%s", sanitized_label,
             adf->original_file_extension ? adf->original_file_extension : "");
    if (strcmp(current_name, filename) == 0) return;

    if (rename_adf_file(adf, filename) == 0) {
        if (show_verbose_messages) printf("%sRenamed file to: %s%s\n", C_GOOD, filename, C_RST);
    } else if (show_verbose_messages) {
        printf("%sFailed to rename file.%s\n", C_BAD, C_RST);
    }
}

static void adfw_print_similarity_candidates(const struct_vector_t *matches) {
    size_t candidate_count = struct_vector_size(matches);
    size_t displayed_count = candidate_count;
    char   header[256];

    if (displayed_count > ADFW_CANDIDATE_DISPLAY_LIMIT) displayed_count = ADFW_CANDIDATE_DISPLAY_LIMIT;
    if (displayed_count == 0) return;

    if (displayed_count < candidate_count) {
        snprintf(header, sizeof(header), "ADF-W candidates: %zu (showing %zu)", candidate_count, displayed_count);
    } else {
        snprintf(header, sizeof(header), "ADF-W candidates: %zu", candidate_count);
    }
    print_header(header, C_HEADER, NULL, HDR_STYLE_DOUBLE);

    for (size_t index = 0; index < displayed_count; index++) {
        const AdfwMatch *match = (const AdfwMatch *)struct_vector_get(matches, index);
        const char      *name = match->entry_index < filenames->size ? filenames->data[match->entry_index] : "unknown";
        printf("  %zu. %.1f%% %s\n", index + 1,
               (double)match->matched_tracks * 100.0 / match->total_tracks, name);
    }
}

static bool adfw_track_matches_entry(uint16_t track_index, uint16_t track_crc, uint32_t entry_index) {
    uint32_t *adf_ids = NULL;
    size_t    count = 0;

    if (track_lookup_adf_ids(track_manager, track_index, track_crc, &adf_ids, &count) != 0) return false;

    for (size_t index = 0; index < count; index++) {
        if (adf_ids[index] == entry_index) return true;
    }
    return false;
}

static void adfw_print_track_layout(const ADF_File *adf, const AdfwMatch *match,
                                    const bool ignored_tracks[160]) {
    size_t max_tracks = adf->original_num_sectors / SECTORS_PER_TRACK;
    bool    track_matches[160] = {false};
    char    header[256];

    if (max_tracks > 160) max_tracks = 160;

    for (uint16_t track_index = 0; track_index < max_tracks; track_index++) {
        size_t track_offset = (size_t)track_index * TRACK_SIZE;
        if ((ignored_tracks && ignored_tracks[track_index]) || track_offset + TRACK_SIZE > adf->filesize) continue;

        uint16_t track_crc = calculate_crc16(mem_buffer_borrow(adf->data + track_offset, TRACK_SIZE), 1);
        track_matches[track_index] = adfw_track_matches_entry(track_index, track_crc, match->entry_index);
    }

    snprintf(header, sizeof(header), "Track layout: %.1f%% (o = same, x = different, ? = ignored)",
             (double)match->matched_tracks * 100.0 / match->total_tracks);
    print_header(header, C_HEADER, NULL, HDR_STYLE_DOUBLE);
    printf("   Side 0                  Side 1\n");
    for (size_t row = 0; row < (max_tracks + 19) / 20; row++) {
        printf("   %s|%s", C_UN, C_RST);
        for (size_t column = 0; column < 10; column++) {
            size_t track_index = row * 20 + column * 2;
            if (track_index >= max_tracks) {
                printf(" %s|%s", C_UN, C_RST);
                continue;
            }
            char symbol = ignored_tracks && ignored_tracks[track_index] ? '?' : track_matches[track_index] ? 'o'
                                                                                                           : 'x';
            printf("%s%c%s%s|%s", symbol == 'o' ? C_GOOD : symbol == 'x' ? C_BAD
                                                                         : C_UN,
                   symbol, C_RST, C_UN, C_RST);
        }
        printf("   %s|%s", C_UN, C_RST);
        for (size_t column = 0; column < 10; column++) {
            size_t track_index = row * 20 + column * 2 + 1;
            if (track_index >= max_tracks) {
                printf(" %s|%s", C_UN, C_RST);
                continue;
            }
            char symbol = ignored_tracks && ignored_tracks[track_index] ? '?' : track_matches[track_index] ? 'o'
                                                                                                           : 'x';
            printf("%s%c%s%s|%s", symbol == 'o' ? C_GOOD : symbol == 'x' ? C_BAD
                                                                         : C_UN,
                   symbol, C_RST, C_UN, C_RST);
        }
        printf("\n");
    }
}

// Main identification function
bool identify_adf_in_adfw(ADF_File *adf, int should_rename, int use_cache, int rebuild_cache) {
    if (!adf) {
        log_message(LOG_ERROR, "Invalid ADF file pointer\n");
        return false;
    }

    // Load database on first call
    if (!load_database(use_cache, rebuild_cache)) {
        printf("Can't load ADF-Workshop database. Install *.db files in databases/ADF-W beside the executable.\n");
        return false;
    }

    AdfCrcSet crcs = calculate_adf_crcs(adf);
    size_t    max_tracks = adf->original_num_sectors / SECTORS_PER_TRACK;
    if (max_tracks > 160) max_tracks = 160;
    uint32_t   bad_sector_numbers[15];
    bool       ignored_tracks[160];
    size_t     bad_sector_count = adfw_collect_bad_sectors(adf, bad_sector_numbers, ignored_tracks);
    DiskLabels disk_labels = adf_get_disk_labels(adf, 0);
    AdfwMatch  exact_match = {0};

    if (max_tracks > 0 && adfw_find_exact_match(&crcs, max_tracks, disk_labels.label, &exact_match)) {
        char output_label[_MAX_PATH];
        adfw_format_output_label(&exact_match, output_label, sizeof(output_label));
        adfw_append_match_method_tag(&exact_match, output_label, sizeof(output_label));
        adfw_append_bad_sector_tag(output_label, sizeof(output_label), bad_sector_numbers, bad_sector_count);
        printf("%s => %s%s%s\n", get_path_without_current_directory(adf->filename), C_GOOD, output_label, C_RST);
        if (should_rename) adfw_rename_file(adf, output_label);
        return true;
    }

    ExecutionTimer  *timer = timer_start();
    struct_vector_t *similarity_matches = adfw_find_similarity_matches(adf, disk_labels.label, ignored_tracks);
    double           time_elapsed = timer_stop(timer);
    if (debug) {
        timer_stats(time_elapsed, "Track-based check in DB took");
    }

    if (!similarity_matches || struct_vector_size(similarity_matches) == 0) {
        if (bad_sector_count == 0) {
            printf("%s => %snot found%s\n", get_path_without_current_directory(adf->filename), C_BAD, C_RST);
        } else {
            char output_label[_MAX_PATH];
            get_file_name_without_extension(adf->filename, output_label);
            adfw_append_bad_sector_tag(output_label, sizeof(output_label), bad_sector_numbers, bad_sector_count);
            printf("%s => %s%s%s\n", get_path_without_current_directory(adf->filename), C_GOOD, output_label, C_RST);
            if (should_rename) adfw_rename_file(adf, output_label);
        }
        if (similarity_matches) struct_vector_destroy(similarity_matches);
        return true;
    }

    AdfwMatch selected_match = adfw_select_preferred_match(similarity_matches, disk_labels.label);
    char      output_label[_MAX_PATH];
    adfw_format_output_label(&selected_match, output_label, sizeof(output_label));
    adfw_append_bad_sector_tag(output_label, sizeof(output_label), bad_sector_numbers, bad_sector_count);
    printf("%s => %s%s%s\n", get_path_without_current_directory(adf->filename), C_GOOD, output_label, C_RST);
    if (should_rename) adfw_rename_file(adf, output_label);
    if (show_verbose_messages) {
        adfw_print_track_layout(adf, &selected_match, ignored_tracks);
        adfw_print_similarity_candidates(similarity_matches);
    }
    struct_vector_destroy(similarity_matches);
    return true;
}

size_t adfw_database_entry_count(void) {
    if (!load_database(1, 0)) {
        return 0;
    }
    return filenames->size;
}

// Function to cleanup database resources
void free_adfw_database(void) {
    adf_crc32_manager_destroy(adf_chksums);
    doscopy_crc32_manager_destroy(doscopy_chksums);
    bamcopy_crc32_manager_destroy(bamcopy_chksums);
    string_vector_destroy(filenames);
    track_manager_destroy(track_manager);
    adf_chksums = doscopy_chksums = bamcopy_chksums = NULL;
    filenames = NULL;
    track_manager = NULL;
    entry_index = 0;
    db_loaded = false;
}
