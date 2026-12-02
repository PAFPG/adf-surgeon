#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "globals.h"
#include "../entities/vector.h"
#include "../entities/checksum_entries.h"
#include "tosec.h"
#include "xml.h"
#include "logs.h"
#include "dir_traversal.h"
#include "utils.h"
#include "adf_checksums.h"
#include "color.h"
#include "utils-file.h"
#include "hashes/md5.h"
#include "hashes/crc32.h"

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#endif

// Static database storage
static CRC32Manager    *crc32_chksums = NULL;
static string_vector_t *filenames = NULL;

// Hash index structures containing parallel arrays for space efficiency
typedef struct
{
    uint64_t (*hashes)[2];  // flat array of 2×uint64_t MD5 digests (16 bytes each)
    uint32_t *adf_ids;      // parallel array of ADF IDs
    size_t    count;        // number of entries
    size_t    capacity;     // allocated capacity
} md5_index_t;

typedef struct
{
    uint64_t (*hashes)[3];  // flat array of 3×uint64_t SHA1 digests (24 bytes each)
    uint32_t *adf_ids;      // parallel array of ADF IDs
    size_t    count;        // number of entries
    size_t    capacity;     // allocated capacity
} sha1_index_t;

static md5_index_t  md5_index = {0};
static sha1_index_t sha1_index = {0};

static int    initialized = false;
static bool   db_loaded = false;
static size_t entry_index = 0;

// Cache-related constants
const char *tosec_cache_magic_string = "ADF-Surgeon TOSEC database cache file - Polish Amiga Floppy Preservation Group 2026";
const char *tosec_cache_file_version = "__v2";  // Updated version for indexed structure format

static bool is_amiga_tosec_database(const mem_buffer_t *xml_buffer) {
    const char   amiga_database_prefix[] = "Commodore Amiga";
    char         database_name[256] = {0};
    xml_parser_t parser = xml_parser_init_with_buffer(xml_buffer);

    if (!xml_extract_text_content(&parser, "name", database_name, sizeof(database_name))) {
        return false;
    }

    return strncmp(database_name, amiga_database_prefix, sizeof(amiga_database_prefix) - 1) == 0;
}

static bool is_supported_tosec_rom(const char *disk_name) {
    const char *extension = get_file_extension(disk_name);
    return extension && (strcmpi(extension, ".adf") == 0 || strcmpi(extension, ".ipf") == 0);
}

// Fast MD5 hex string to uint64_t array conversion (32 hex chars = 16 bytes = 2×uint64_t)
static void fast_md5_to_uint64_array(const char *md5_str, uint64_t *array) {
    // MD5 is 32 hex characters = 16 bytes = 2×uint64_t
    // Parse in 8-character chunks using fast_parse_crc32
    uint32_t parts[4];
    parts[0] = fast_parse_crc32(md5_str);       // First 8 chars
    parts[1] = fast_parse_crc32(md5_str + 8);   // Next 8 chars
    parts[2] = fast_parse_crc32(md5_str + 16);  // Next 8 chars
    parts[3] = fast_parse_crc32(md5_str + 24);  // Last 8 chars

    // Combine into uint64_t array (little endian)
    array[0] = ((uint64_t)parts[1] << 32) | parts[0];
    array[1] = ((uint64_t)parts[3] << 32) | parts[2];
}

// Fast SHA1 hex string to uint64_t array conversion (40 hex chars = 20 bytes = 3×uint64_t)
static void fast_sha1_to_uint64_array(const char *sha1_str, uint64_t *array) {
    // SHA1 is 40 hex characters = 20 bytes = 2.5×uint64_t (using 3 for alignment)
    // Parse in 8-character chunks using fast_parse_crc32
    uint32_t parts[5];
    parts[0] = fast_parse_crc32(sha1_str);       // First 8 chars
    parts[1] = fast_parse_crc32(sha1_str + 8);   // Next 8 chars
    parts[2] = fast_parse_crc32(sha1_str + 16);  // Next 8 chars
    parts[3] = fast_parse_crc32(sha1_str + 24);  // Next 8 chars
    parts[4] = fast_parse_crc32(sha1_str + 32);  // Last 8 chars

    // Combine into uint64_t array (little endian)
    array[0] = ((uint64_t)parts[1] << 32) | parts[0];
    array[1] = ((uint64_t)parts[3] << 32) | parts[2];
    array[2] = ((uint64_t)parts[4] << 32) | 0;  // Last part + padding
}

// Index structure for sorting parallel arrays
typedef struct
{
    size_t index;  // Index into parallel arrays
} sort_index_t;

// Global variables for comparison functions to access parallel arrays
static uint64_t (*g_md5_hashes)[2] = NULL;
static uint64_t (*g_sha1_hashes)[3] = NULL;

// Helper function for MD5 comparison using indices
static int compare_md5_indices(const void *a, const void *b) {
    const sort_index_t *ia = (const sort_index_t *)a;
    const sort_index_t *ib = (const sort_index_t *)b;

    const uint64_t *ha = g_md5_hashes[ia->index];
    const uint64_t *hb = g_md5_hashes[ib->index];

    if (ha[0] < hb[0]) return -1;
    if (ha[0] > hb[0]) return 1;
    if (ha[1] < hb[1]) return -1;
    if (ha[1] > hb[1]) return 1;
    return 0;
}

// Helper function for SHA1 comparison using indices
static int compare_sha1_indices(const void *a, const void *b) {
    const sort_index_t *ia = (const sort_index_t *)a;
    const sort_index_t *ib = (const sort_index_t *)b;

    const uint64_t *ha = g_sha1_hashes[ia->index];
    const uint64_t *hb = g_sha1_hashes[ib->index];

    if (ha[0] < hb[0]) return -1;
    if (ha[0] > hb[0]) return 1;
    if (ha[1] < hb[1]) return -1;
    if (ha[1] > hb[1]) return 1;
    if (ha[2] < hb[2]) return -1;
    if (ha[2] > hb[2]) return 1;
    return 0;
}

// Helper function to resize hash index arrays when needed
static int resize_hash_arrays_if_needed(void) {
    // Resize MD5 index arrays if needed
    if (md5_index.count >= md5_index.capacity) {
        size_t new_capacity = md5_index.capacity * 2;
        if (new_capacity < md5_index.count + 100) {
            new_capacity = md5_index.count + 1000;  // Add some extra space
        }

        uint64_t(*new_md5_hashes)[2] = (uint64_t(*)[2])realloc(md5_index.hashes, new_capacity * sizeof(uint64_t[2]));
        uint32_t *new_md5_adf_ids = (uint32_t *)realloc(md5_index.adf_ids, new_capacity * sizeof(uint32_t));
        if (!new_md5_hashes || !new_md5_adf_ids) {
            return 0;  // Failed to resize
        }

        md5_index.hashes = new_md5_hashes;
        md5_index.adf_ids = new_md5_adf_ids;
        md5_index.capacity = new_capacity;
    }

    // Resize SHA1 index arrays if needed
    if (sha1_index.count >= sha1_index.capacity) {
        size_t new_capacity = sha1_index.capacity * 2;
        if (new_capacity < sha1_index.count + 100) {
            new_capacity = sha1_index.count + 1000;  // Add some extra space
        }

        uint64_t(*new_sha1_hashes)[3] = (uint64_t(*)[3])realloc(sha1_index.hashes, new_capacity * sizeof(uint64_t[3]));
        uint32_t *new_sha1_adf_ids = (uint32_t *)realloc(sha1_index.adf_ids, new_capacity * sizeof(uint32_t));
        if (!new_sha1_hashes || !new_sha1_adf_ids) {
            return 0;  // Failed to resize
        }

        sha1_index.hashes = new_sha1_hashes;
        sha1_index.adf_ids = new_sha1_adf_ids;
        sha1_index.capacity = new_capacity;
    }

    return 1;  // Success
}

// Helper function to check if an MD5 hash already exists
static int md5_hash_exists(const uint64_t hash[2]) {
    for (size_t i = 0; i < md5_index.count; i++) {
        if (md5_index.hashes[i][0] == hash[0] && md5_index.hashes[i][1] == hash[1]) {
            return 1;  // Found duplicate
        }
    }
    return 0;  // No duplicate
}

// Helper function to check if a SHA1 hash already exists
static int sha1_hash_exists(const uint64_t hash[3]) {
    for (size_t i = 0; i < sha1_index.count; i++) {
        if (sha1_index.hashes[i][0] == hash[0] &&
            sha1_index.hashes[i][1] == hash[1] &&
            sha1_index.hashes[i][2] == hash[2]) {
            return 1;  // Found duplicate
        }
    }
    return 0;  // No duplicate
}

// Parse ROM entry from XML
rom_entry_t parse_rom(xml_parser_t *parser) {
    rom_entry_t rom = {0};

    if (!xml_find_opening_tag(parser, "rom")) {
        return rom;
    }

    // Extract attributes
    char temp_buffer[256];

    if (xml_extract_attribute(parser, "name", temp_buffer, sizeof(temp_buffer))) {
        strncpy(rom.disk_name, temp_buffer, sizeof(rom.disk_name) - 1);
        rom.disk_name[sizeof(rom.disk_name) - 1] = '\0';
    }

    if (xml_extract_attribute(parser, "size", temp_buffer, sizeof(temp_buffer))) {
        rom.size = (uint32_t)atol(temp_buffer);
    }

    if (xml_extract_attribute(parser, "crc", temp_buffer, sizeof(temp_buffer))) {
        rom.crc = fast_parse_crc32(temp_buffer);
    }

    if (xml_extract_attribute(parser, "md5", temp_buffer, sizeof(temp_buffer))) {
        strncpy(rom.md5, temp_buffer, sizeof(rom.md5) - 1);
        rom.md5[sizeof(rom.md5) - 1] = '\0';
    }

    if (xml_extract_attribute(parser, "sha1", temp_buffer, sizeof(temp_buffer))) {
        strncpy(rom.sha1, temp_buffer, sizeof(rom.sha1) - 1);
        rom.sha1[sizeof(rom.sha1) - 1] = '\0';
    }

    // Skip to end of ROM tag
    const char *tag_end = strchr(parser->xml + parser->pos, '>');
    if (tag_end) {
        parser->pos = tag_end - parser->xml + 1;
    }

    return rom;
}

// Parse TOSEC game from XML
tosec_game_t parse_tosec_game(xml_parser_t *parser) {
    tosec_game_t game = {0};
    game.roms = struct_vector_create(sizeof(rom_entry_t));

    if (!xml_find_opening_tag(parser, "game")) {
        return game;
    }

    // Extract game name from attribute
    xml_extract_attribute(parser, "name", game.name, sizeof(game.name));

    // Find game content
    const char *content_start = strchr(parser->xml + parser->pos, '>');
    if (!content_start) return game;
    content_start++;

    const char *content_end = strstr(content_start, "</game>");
    if (!content_end) return game;

    // Create substring for this game
    size_t content_len = content_end - content_start;
    char  *content = malloc(content_len + 1);
    strncpy(content, content_start, content_len);
    content[content_len] = '\0';

    xml_parser_t sub_parser = xml_parser_init(content);

    // Parse ROM entries
    sub_parser.pos = 0;
    while (sub_parser.pos < sub_parser.len) {
        if (xml_find_opening_tag(&sub_parser, "rom")) {
            size_t start = sub_parser.pos;
            rom_entry_t rom = parse_rom(&sub_parser);
            if (sub_parser.pos <= start) break;
            if (strlen(rom.disk_name) > 0) {
                struct_vector_push(game.roms, &rom);
            }
        } else {
            sub_parser.pos++;
            if (sub_parser.pos >= sub_parser.len) break;
        }
    }

    free(content);

    // Update main parser position
    parser->pos = content_end - parser->xml + 7;  // strlen("</game>")

    return game;
}

// Parse TOSEC games from XML buffer and add fingerprints to global database
void parse_tosec_from_xml_buffer(const mem_buffer_t *xml_buffer) {
    if (!xml_buffer || !xml_buffer->data || !crc32_chksums || !filenames || !is_amiga_tosec_database(xml_buffer)) return;

    xml_parser_t parser = xml_parser_init_with_buffer(xml_buffer);

    while (parser.pos < parser.len) {
        xml_skip_whitespace(&parser);
        if (parser.pos >= parser.len) break;

        if (xml_find_opening_tag(&parser, "game")) {
            size_t start = parser.pos;
            tosec_game_t game = parse_tosec_game(&parser);
            if (parser.pos <= start) {
                cleanup_tosec_game(&game);
                break;
            }
            if (strlen(game.name) > 0) {
                // Add all ROM entries to global database
                for (size_t i = 0; i < struct_vector_size(game.roms); i++) {
                    rom_entry_t *rom = (rom_entry_t *)struct_vector_get(game.roms, i);
                    if (rom && strlen(rom->disk_name) > 0 && is_supported_tosec_rom(rom->disk_name)) {
                        // Ensure we have space for new hash entries
                        if (!resize_hash_arrays_if_needed()) {
                            log_message(LOG_ERROR, "Failed to resize hash arrays\n");
                            cleanup_tosec_game(&game);
                            return;
                        }

                        crc32_entry_add(crc32_chksums, rom->crc, entry_index);

                        // Add filename to string vector
                        string_vector_push(filenames, rom->disk_name);

                        // Add MD5 hash if present
                        if (strlen(rom->md5) > 0) {
                            uint64_t md5_hash[2];
                            fast_md5_to_uint64_array(rom->md5, md5_hash);

                            md5_index.hashes[md5_index.count][0] = md5_hash[0];
                            md5_index.hashes[md5_index.count][1] = md5_hash[1];
                            md5_index.adf_ids[md5_index.count] = entry_index;
                            md5_index.count++;
                        }

                        // Add SHA1 hash if present
                        if (strlen(rom->sha1) > 0) {
                            uint64_t sha1_hash[3];
                            fast_sha1_to_uint64_array(rom->sha1, sha1_hash);

                            sha1_index.hashes[sha1_index.count][0] = sha1_hash[0];
                            sha1_index.hashes[sha1_index.count][1] = sha1_hash[1];
                            sha1_index.hashes[sha1_index.count][2] = sha1_hash[2];
                            sha1_index.adf_ids[sha1_index.count] = entry_index;
                            sha1_index.count++;
                        }

                        entry_index++;
                    }
                }
            }
            cleanup_tosec_game(&game);
        } else {
            parser.pos++;
        }
    }
}

// Initialize TOSEC database
int tosec_init(void) {
    if (initialized) {
        return 1;  // Already initialized
    }

    crc32_chksums = crc32_manager_create();
    filenames = string_vector_create(4);

    // Initialize hash index structures with initial capacity
    md5_index.capacity = 1000;  // Start with space for 1000 entries
    sha1_index.capacity = 1000;
    md5_index.hashes = (uint64_t(*)[2])malloc(md5_index.capacity * sizeof(uint64_t[2]));
    md5_index.adf_ids = (uint32_t *)malloc(md5_index.capacity * sizeof(uint32_t));
    sha1_index.hashes = (uint64_t(*)[3])malloc(sha1_index.capacity * sizeof(uint64_t[3]));
    sha1_index.adf_ids = (uint32_t *)malloc(sha1_index.capacity * sizeof(uint32_t));
    md5_index.count = 0;
    sha1_index.count = 0;

    if (!crc32_chksums || !filenames || !md5_index.hashes || !md5_index.adf_ids || !sha1_index.hashes || !sha1_index.adf_ids) {
        if (crc32_chksums) crc32_manager_destroy(crc32_chksums);
        if (filenames) string_vector_destroy(filenames);
        if (md5_index.hashes) free(md5_index.hashes);
        if (md5_index.adf_ids) free(md5_index.adf_ids);
        if (sha1_index.hashes) free(sha1_index.hashes);
        if (sha1_index.adf_ids) free(sha1_index.adf_ids);
        return 0;
    }

    entry_index = 0;
    db_loaded = false;
    initialized = 1;
    return 1;
}

// Clean up TOSEC database
void tosec_cleanup(void) {
    if (crc32_chksums) {
        crc32_manager_destroy(crc32_chksums);
        crc32_chksums = NULL;
    }
    if (filenames) {
        string_vector_destroy(filenames);
        filenames = NULL;
    }
    if (md5_index.hashes) {
        free(md5_index.hashes);
        md5_index.hashes = NULL;
    }
    if (md5_index.adf_ids) {
        free(md5_index.adf_ids);
        md5_index.adf_ids = NULL;
    }
    if (sha1_index.hashes) {
        free(sha1_index.hashes);
        sha1_index.hashes = NULL;
    }
    if (sha1_index.adf_ids) {
        free(sha1_index.adf_ids);
        sha1_index.adf_ids = NULL;
    }
    entry_index = 0;
    md5_index.count = 0;
    sha1_index.count = 0;
    md5_index.capacity = 0;
    sha1_index.capacity = 0;
    db_loaded = false;
    initialized = 0;
}

// String comparison function for sorting file list
static int string_compare_tosec(const void *a, const void *b) {
    const char *str_a = *(const char **)a;
    const char *str_b = *(const char **)b;
    return strcmp(str_a, str_b);
}

// Calculate hash of TOSEC database files for cache validation
MD5Context calculate_tosec_cache_hash(const char *dbDirPath) {
    MD5Context ctx;
    md5Init(&ctx);

    // Set up file iterator for *.dat files
    string_vector_t allowed_extensions = {0};
    string_vector_init(&allowed_extensions, 1);
    string_vector_push(&allowed_extensions, ".dat");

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

    // Collect all *.dat files with their sizes
    while (get_next_file_with_size_and_date(&iter, file_path, file_name, &file_size, timestamp)) {
        // Create combined string: filepath + "|" + filesize + "|" + timestamp
        char combined[_MAX_PATH + 32];
        snprintf(combined, sizeof(combined), "%s|%zu|%s", get_last_path_component(file_path), file_size, timestamp);
        string_vector_push(file_list, combined);
    }

    // Clean up iterator
    free_iterator(&iter);
    string_vector_cleanup(&allowed_extensions);

    // Sort the file list to ensure consistent ordering
    if (file_list->size > 1) {
        qsort(file_list->data, file_list->size, sizeof(char *), string_compare_tosec);
    }

    // Now calculate hash from the sorted list
    for (size_t i = 0; i < file_list->size; i++) {
        md5Update(&ctx, (uint8_t *)file_list->data[i], strlen(file_list->data[i]));
    }

    // Cleanup
    string_vector_destroy(file_list);

    md5Finalize(&ctx);
    return ctx;
}

// Save TOSEC database cache
void save_tosec_database_cache(const char *cachePath, MD5Context *ctx) {
    FILE *f = fopen(cachePath, "wb");
    if (!f) {
        if (debug) {
            perror("Error opening TOSEC database cache for writing");
        }
        return;
    }

    // Save file magic string
    fwrite(tosec_cache_magic_string, sizeof(char), strlen(tosec_cache_magic_string), f);

    // Save cache file version
    fwrite(tosec_cache_file_version, sizeof(char), strlen(tosec_cache_file_version), f);

    // Save ctx.digest (16 bytes) first
    fwrite(ctx->digest, sizeof(uint8_t), 16, f);

    int bytes_written = 0;

    // Serialize the CRC32 index and filenames
    size_t size = 0;

    size = crc32_index_serialize(crc32_chksums, f);
    if (debug) {
        printf("Serialized CRC32 index size: %s\n", format_size(size));
    }
    bytes_written += size;

    size = string_vector_serialize_front_coded(filenames, f);
    if (debug) {
        printf("Serialized filenames size: %s\n", format_size(size));
    }
    bytes_written += size;

    // Serialize MD5 hash entries (index structure)
    size = fwrite(&md5_index.count, sizeof(size_t), 1, f);
    bytes_written += size * sizeof(size_t);

    if (md5_index.count > 0) {
        // Write hash arrays
        size = fwrite(md5_index.hashes, sizeof(uint64_t[2]), md5_index.count, f);
        bytes_written += size * sizeof(uint64_t[2]);
        // Write ID arrays
        size = fwrite(md5_index.adf_ids, sizeof(uint32_t), md5_index.count, f);
        bytes_written += size * sizeof(uint32_t);
        if (debug) {
            printf("Serialized MD5 parallel arrays size: %s\n", format_size(md5_index.count * (sizeof(uint64_t[2]) + sizeof(uint32_t))));
        }
    }

    // Serialize SHA1 hash entries (index structure)
    fwrite(&sha1_index.count, sizeof(size_t), 1, f);
    bytes_written += sizeof(size_t);
    if (sha1_index.count > 0) {
        // Write hash arrays
        size = fwrite(sha1_index.hashes, sizeof(uint64_t[3]), sha1_index.count, f);
        bytes_written += size * sizeof(uint64_t[3]);
        // Write ID arrays
        size = fwrite(sha1_index.adf_ids, sizeof(uint32_t), sha1_index.count, f);
        bytes_written += size * sizeof(uint32_t);
        if (debug) {
            printf("Serialized SHA1 parallel arrays size: %s\n", format_size(sha1_index.count * (sizeof(uint64_t[3]) + sizeof(uint32_t))));
        }
    }

    if (debug) {
        printf("TOSEC database saved to %s, cache size: %s\n", cachePath, format_size(bytes_written));
    }

    fclose(f);
}

// Load TOSEC database cache
bool load_tosec_database_cache(const char *cachePath, const MD5Context *ctx) {
    FILE *f = fopen(cachePath, "rb");
    if (!f) {
        if (debug) {
            perror("Error opening TOSEC database cache");
        }
        return false;
    }

    // Validate the cache identity before trusting it in cache-only deployments.
    size_t magic_length = strlen(tosec_cache_magic_string);
    char   magic[128] = {0};
    if (magic_length >= sizeof(magic) ||
        fread(magic, sizeof(char), magic_length, f) != magic_length ||
        memcmp(magic, tosec_cache_magic_string, magic_length) != 0) {
        if (debug) {
            log_message(LOG_WARNING, "TOSEC database cache magic mismatch\n");
        }
        fclose(f);
        return false;
    }

    // Read cache file version
    char   version[4] = {0};
    size_t version_length = strlen(tosec_cache_file_version);
    if (fread(version, sizeof(char), version_length, f) != version_length ||
        memcmp(version, tosec_cache_file_version, version_length) != 0) {
        if (debug) {
            log_message(LOG_WARNING, "TOSEC database cache version mismatch\n");
        }
        fclose(f);
        return false;
    }

    // The source fingerprint can only be checked when the source database is
    // installed. A valid cache remains usable as a standalone distribution.
    uint8_t md5_buffer[16];
    if (fread(md5_buffer, sizeof(uint8_t), 16, f) != 16) {
        if (debug) {
            log_message(LOG_WARNING, "TOSEC database cache header is truncated\n");
        }
        fclose(f);
        return false;
    }
    if (ctx && memcmp(md5_buffer, ctx->digest, 16) != 0) {
        if (debug) {
            log_message(LOG_WARNING, "TOSEC database cache MD5 mismatch\n");
        }
        fclose(f);
        return false;
    }

    // Load the cached data into the global managers
    crc32_index_deserialize(crc32_chksums, f);
    string_vector_deserialize_front_coded(filenames, f);

    // Deserialize MD5 hash entries
    fread(&md5_index.count, sizeof(size_t), 1, f);
    if (md5_index.count > 0) {
        // Ensure we have enough space for index arrays
        if (md5_index.count > md5_index.capacity) {
            md5_index.capacity = md5_index.count + 1000;  // Add some extra space
            md5_index.hashes = (uint64_t(*)[2])realloc(md5_index.hashes, md5_index.capacity * sizeof(uint64_t[2]));
            md5_index.adf_ids = (uint32_t *)realloc(md5_index.adf_ids, md5_index.capacity * sizeof(uint32_t));
            if (!md5_index.hashes || !md5_index.adf_ids) {
                fclose(f);
                return false;
            }
        }
        // Read parallel arrays
        fread(md5_index.hashes, sizeof(uint64_t[2]), md5_index.count, f);
        fread(md5_index.adf_ids, sizeof(uint32_t), md5_index.count, f);
    }

    // Deserialize SHA1 hash entries (index structure)
    fread(&sha1_index.count, sizeof(size_t), 1, f);
    if (sha1_index.count > 0) {
        // Ensure we have enough space for index arrays
        if (sha1_index.count > sha1_index.capacity) {
            sha1_index.capacity = sha1_index.count + 1000;  // Add some extra space
            sha1_index.hashes = (uint64_t(*)[3])realloc(sha1_index.hashes, sha1_index.capacity * sizeof(uint64_t[3]));
            sha1_index.adf_ids = (uint32_t *)realloc(sha1_index.adf_ids, sha1_index.capacity * sizeof(uint32_t));
            if (!sha1_index.hashes || !sha1_index.adf_ids) {
                fclose(f);
                return false;
            }
        }
        // Read parallel arrays
        fread(sha1_index.hashes, sizeof(uint64_t[3]), sha1_index.count, f);
        fread(sha1_index.adf_ids, sizeof(uint32_t), sha1_index.count, f);
    }

    entry_index = filenames->size;

    fclose(f);
    return true;
}

// Helper function to build checksum index
static int build_checksum_index(const char *index_name, int (*build_func)(CRC32Manager *), CRC32Manager *manager, void (*destroy_func)(CRC32Manager *)) {
    ExecutionTimer *timer = timer_start_print_debug("Building index of %s...", index_name);

    if (build_func(manager) != 0) {
        printf("Failed to build %s index\n", index_name);
        destroy_func(manager);
        timer_stop(timer);
        return 1;
    }

    timer_stop_print_time_only(timer);
    return 0;
}

// Sort parallel hash arrays for fast binary search
static void sort_hash_arrays(void) {
    if (md5_index.count > 0) {
        ExecutionTimer *timer = timer_start_print_debug("Sorting MD5 hashes...");

        // Create index array
        sort_index_t *indices = (sort_index_t *)malloc(md5_index.count * sizeof(sort_index_t));
        if (!indices) return;

        for (size_t i = 0; i < md5_index.count; i++) {
            indices[i].index = i;
        }

        // Set global reference for comparison
        g_md5_hashes = md5_index.hashes;

        // Sort indices based on hash values
        qsort(indices, md5_index.count, sizeof(sort_index_t), compare_md5_indices);

        // Create temporary arrays to store sorted data
        uint64_t(*temp_hashes)[2] = (uint64_t(*)[2])malloc(md5_index.count * sizeof(uint64_t[2]));
        uint32_t *temp_ids = (uint32_t *)malloc(md5_index.count * sizeof(uint32_t));

        if (temp_hashes && temp_ids) {
            // Copy data in sorted order
            for (size_t i = 0; i < md5_index.count; i++) {
                size_t src_idx = indices[i].index;
                temp_hashes[i][0] = md5_index.hashes[src_idx][0];
                temp_hashes[i][1] = md5_index.hashes[src_idx][1];
                temp_ids[i] = md5_index.adf_ids[src_idx];
            }

            // Copy back to original arrays
            memcpy(md5_index.hashes, temp_hashes, md5_index.count * sizeof(uint64_t[2]));
            memcpy(md5_index.adf_ids, temp_ids, md5_index.count * sizeof(uint32_t));

            free(temp_hashes);
            free(temp_ids);
        }

        free(indices);
        timer_stop_print_time_only(timer);
    }

    if (sha1_index.count > 0) {
        ExecutionTimer *timer = timer_start_print_debug("Sorting SHA1 hashes...");

        // Create index array
        sort_index_t *indices = (sort_index_t *)malloc(sha1_index.count * sizeof(sort_index_t));
        if (!indices) return;

        for (size_t i = 0; i < sha1_index.count; i++) {
            indices[i].index = i;
        }

        // Set global reference for comparison
        g_sha1_hashes = sha1_index.hashes;

        // Sort indices based on hash values
        qsort(indices, sha1_index.count, sizeof(sort_index_t), compare_sha1_indices);

        // Create temporary arrays to store sorted data
        uint64_t(*temp_hashes)[3] = (uint64_t(*)[3])malloc(sha1_index.count * sizeof(uint64_t[3]));
        uint32_t *temp_ids = (uint32_t *)malloc(sha1_index.count * sizeof(uint32_t));

        if (temp_hashes && temp_ids) {
            // Copy data in sorted order
            for (size_t i = 0; i < sha1_index.count; i++) {
                size_t src_idx = indices[i].index;
                temp_hashes[i][0] = sha1_index.hashes[src_idx][0];
                temp_hashes[i][1] = sha1_index.hashes[src_idx][1];
                temp_hashes[i][2] = sha1_index.hashes[src_idx][2];
                temp_ids[i] = sha1_index.adf_ids[src_idx];
            }

            // Copy back to original arrays
            memcpy(sha1_index.hashes, temp_hashes, sha1_index.count * sizeof(uint64_t[3]));
            memcpy(sha1_index.adf_ids, temp_ids, sha1_index.count * sizeof(uint32_t));

            free(temp_hashes);
            free(temp_ids);
        }

        free(indices);
        timer_stop_print_time_only(timer);
    }
}

// Load TOSEC database from all .dat files
int tosec_load_database(void) {
    return tosec_load_database_with_cache(1, 0);
}

// Load TOSEC database with caching support
int tosec_load_database_with_cache(int use_cache, int rebuild_cache) {
    // TOSEC hashes are parsed through fast_parse_crc32.  Initialize the lookup
    // table here so every public loading path works, including --list-db.
    init_hex_lookup();

    if (!initialized && !tosec_init()) {
        return 0;
    }

    // If we already have entries loaded, don't reload
    if (db_loaded && crc32_chksums && filenames && filenames->size > 0) {
        return 1;
    }

    char *exe_dir = get_exe_directory();
    if (!exe_dir) {
        return 0;
    }

    ExecutionTimer *timer_db_loading = timer_start();

    // Construct database directory path
    char database_path[_MAX_PATH];
    char cache_path[_MAX_PATH];
#ifdef __linux__
    /* Keep native identification read-only; the binary cache uses host ABI types. */
    use_cache = 0;
    if (!join_path(database_path, sizeof(database_path), exe_dir, "databases/TOSEC", '/')) {
        timer_stop(timer_db_loading);
        return 0;
    }
#else
    snprintf(database_path, sizeof(database_path), "%s\\databases\\TOSEC", exe_dir);
    snprintf(cache_path, sizeof(cache_path), "%s\\databases\\tosec.cache", exe_dir);
#endif

    MD5Context ctx;
    bool       loaded_from_cache = false;

    if (use_cache) {
        const MD5Context *source_hash = NULL;
        if (is_file_or_directory(database_path) == IS_PATH_DIR) {
            ExecutionTimer *timer_cache_hash = timer_start_print_debug("Calculating TOSEC database cache hash...");
            ctx = calculate_tosec_cache_hash(database_path);
            source_hash = &ctx;
            timer_stop_print_time_only(timer_cache_hash);
        }

        if (file_exists(cache_path) && !rebuild_cache) {
            if (load_tosec_database_cache(cache_path, source_hash)) {
                loaded_from_cache = true;
                db_loaded = true;

                // Fingerprints are already sorted when loaded from cache
                // No need to sort again since they were sorted before saving

                timer_stop_print(timer_db_loading, "TOSEC database cache loaded");
                if (show_verbose_messages) {
                    printf("Loaded %s%zu%s entries from TOSEC cache\n", C_GOOD, filenames->size, C_RST);
                }
            } else {
                if (debug) {
                    log_message(LOG_WARNING, "Failed to load TOSEC database cache from %s\n", cache_path);
                }
            }
        }
    }

    if (!loaded_from_cache) {
        // Set up allowed extensions for .dat files
        string_vector_t allowed_extensions = {0};
        string_vector_init(&allowed_extensions, 1);
        string_vector_push(&allowed_extensions, ".dat");

        // Initialize file iterator
        FileIterator iter;
        if (!init_iterator(&iter, database_path, 1, &allowed_extensions)) {
            string_vector_cleanup(&allowed_extensions);
            timer_stop(timer_db_loading);
            return 0;
        }

        int  loaded_files = 0;
        char file_path[_MAX_PATH];
        char file_name[_MAX_PATH];

        ExecutionTimer *timer_db_parsing = timer_start_print_debug("Parsing TOSEC database files...\n");

        // Process all .dat files
        while (get_next_file(&iter, file_path, file_name)) {
            mem_buffer_t xml_buffer = file_read_binary(file_path);
            if (xml_buffer.data) {
                if (debug) {
                    printf("Loading TOSEC db file: %s\n", file_name);
                }

                /* The XML helpers use C string searches even with an explicit length. */
                if (mem_buffer_append(&xml_buffer, "", 1) == 0) {
                    --xml_buffer.size;
                    parse_tosec_from_xml_buffer(&xml_buffer);
                    loaded_files++;
                }
                mem_buffer_free(&xml_buffer);
            }
        }

#ifdef __linux__
        if (iter.error) loaded_files = 0;
#endif
        free_iterator(&iter);
        string_vector_cleanup(&allowed_extensions);

        timer_stop_print(timer_db_parsing, "Parsed TOSEC database files");

        if (loaded_files == 0) {
            timer_stop(timer_db_loading);
            return 0;
        }

        // Build checksum index for fast lookups
        if (build_checksum_index("CRC32", &build_crc32_index_radix, crc32_chksums, &crc32_manager_destroy) != 0) {
            timer_stop(timer_db_loading);
            return 0;
        }

        // Sort hash arrays for fast binary search
        sort_hash_arrays();

        db_loaded = true;

        if (debug) {
            printf("Loaded %d TOSEC database files with %zu ROM entries\n", loaded_files, filenames->size);
        }

        if (use_cache && loaded_files > 0) {
            // Save the database cache for future use
            save_tosec_database_cache(cache_path, &ctx);
        }
        timer_stop_print(timer_db_loading, "Loaded TOSEC database");
    }

    return filenames && filenames->size > 0;
}

size_t tosec_database_entry_count(void) {
    if (!tosec_load_database_with_cache(1, 0)) {
        return 0;
    }
    return filenames->size;
}

// Find ROM by CRC32 using CRC32Manager fast lookup
const char *find_rom_by_crc(uint32_t crc32) {
    if (!crc32_chksums || !filenames) return NULL;

    uint32_t *adf_ids;
    size_t    count = 0;
    int       result = crc32_lookup_adf_ids(crc32_chksums, crc32, &adf_ids, &count);

    if (result != 0 || count == 0) {
        return NULL;
    }

    // Return first match filename using the index
    uint32_t index = adf_ids[0];
    if (index < filenames->size) {
        return string_vector_get(filenames, index);
    }

    return NULL;
}

// Binary search for MD5 in index structure
static int binary_search_md5(const uint64_t target[2]) {
    if (md5_index.count == 0) return -1;

    int left = 0;
    int right = md5_index.count - 1;

    while (left <= right) {
        int mid = left + (right - left) / 2;

        // Compare first uint64_t
        if (md5_index.hashes[mid][0] < target[0]) {
            left = mid + 1;
        } else if (md5_index.hashes[mid][0] > target[0]) {
            right = mid - 1;
        } else {
            // First uint64_t matches, compare second
            if (md5_index.hashes[mid][1] < target[1]) {
                left = mid + 1;
            } else if (md5_index.hashes[mid][1] > target[1]) {
                right = mid - 1;
            } else {
                return mid;  // Found exact match
            }
        }
    }

    return -1;  // Not found
}

// Binary search for SHA1 in index structure
static int binary_search_sha1(const uint64_t target[3]) {
    if (sha1_index.count == 0) return -1;

    int left = 0;
    int right = sha1_index.count - 1;

    while (left <= right) {
        int mid = left + (right - left) / 2;

        // Compare first uint64_t
        if (sha1_index.hashes[mid][0] < target[0]) {
            left = mid + 1;
        } else if (sha1_index.hashes[mid][0] > target[0]) {
            right = mid - 1;
        } else {
            // First uint64_t matches, compare second
            if (sha1_index.hashes[mid][1] < target[1]) {
                left = mid + 1;
            } else if (sha1_index.hashes[mid][1] > target[1]) {
                right = mid - 1;
            } else {
                // Second uint64_t matches, compare third
                if (sha1_index.hashes[mid][2] < target[2]) {
                    left = mid + 1;
                } else if (sha1_index.hashes[mid][2] > target[2]) {
                    right = mid - 1;
                } else {
                    return mid;  // Found exact match
                }
            }
        }
    }

    return -1;  // Not found
}

// Find ROM by MD5 using index structure binary search
const char *find_rom_by_md5(const char *md5) {
    if (!md5_index.hashes || !md5_index.adf_ids || !filenames || !md5 || md5_index.count == 0) return NULL;

    // Convert hex string to uint64_t array for comparison using fast function
    uint64_t target_hash[2];
    fast_md5_to_uint64_array(md5, target_hash);

    // Binary search in index structure
    int index = binary_search_md5(target_hash);

    if (index >= 0 && md5_index.adf_ids[index] < filenames->size) {
        return string_vector_get(filenames, md5_index.adf_ids[index]);
    }

    return NULL;
}

// Find ROM by SHA1 using index structure binary search
const char *find_rom_by_sha1(const char *sha1) {
    if (!sha1_index.hashes || !sha1_index.adf_ids || !filenames || !sha1 || sha1_index.count == 0) return NULL;

    // Convert hex string to uint64_t array for comparison using fast function
    uint64_t target_hash[3];
    fast_sha1_to_uint64_array(sha1, target_hash);

    // Binary search in index structure
    int index = binary_search_sha1(target_hash);

    if (index >= 0 && sha1_index.adf_ids[index] < filenames->size) {
        return string_vector_get(filenames, sha1_index.adf_ids[index]);
    }

    return NULL;
}

// Print functions
void print_rom(const rom_entry_t *rom) {
    if (!rom) return;

    printf("  Entry: %s\n", rom->game_name);
    printf("    Disk Name: %s\n", replace_ampersand(rom->disk_name));
    printf("    Size: %u bytes\n", rom->size);
    printf("    CRC32: %08X\n", rom->crc);
    printf("    MD5: %s\n", rom->md5);
    printf("    SHA1: %s\n", rom->sha1);
}

static bool is_invalid_output_character(unsigned char character) {
    return character < 32 || character == '<' || character == '>' || character == ':' ||
           character == '"' || character == '/' || character == '\\' || character == '|' ||
           character == '?' || character == '*';
}

void sanitize_adf_output_label(const char *label, char *output, size_t output_size) {
    size_t output_index = 0;
    bool   previous_was_invalid = false;

    if (output_size == 0) return;

    for (size_t input_index = 0; label && label[input_index] != '\0'; input_index++) {
        unsigned char character = (unsigned char)label[input_index];
        if (is_invalid_output_character(character)) {
            if (!previous_was_invalid && output_index + 1 < output_size) {
                output[output_index++] = '_';
            }
            previous_was_invalid = true;
        } else if (character == ' ') {
            if (output_index > 0 && output[output_index - 1] != ' ' && output_index + 1 < output_size) {
                output[output_index++] = ' ';
            }
            previous_was_invalid = false;
        } else {
            if (output_index + 1 < output_size) {
                output[output_index++] = (char)character;
            }
            previous_was_invalid = false;
        }
    }
    output[output_index] = '\0';

    size_t start_index = 0;
    while (output[start_index] == ' ' || output[start_index] == '.') {
        start_index++;
    }
    if (start_index > 0) {
        memmove(output, output + start_index, output_index - start_index + 1);
        output_index -= start_index;
    }

    while (output_index > 0 && (output[output_index - 1] == ' ' || output[output_index - 1] == '.')) {
        output[--output_index] = '\0';
    }

    if (output[0] == '\0') {
        snprintf(output, output_size, "Unknown");
    }
}

static void build_tosec_rename_filename(const char *matched_filename, const char *extension, char *output, size_t output_size) {
    char label[_MAX_PATH];
    char sanitized_label[_MAX_PATH];

    get_file_name_without_extension(matched_filename, label);
    sanitize_adf_output_label(label, sanitized_label, sizeof(sanitized_label));
    snprintf(output, output_size, "%s%s", sanitized_label, extension ? extension : "");
}

static const char *find_image_in_tosec_source(const mem_buffer_t *source, RecognizeBy by) {
    if (!source || !source->data || source->size == 0) {
        return NULL;
    }

    if (by == RECOGNIZE_BY_CRC32) {
        return find_rom_by_crc(calculate_crc32(*source));
    } else if (by == RECOGNIZE_BY_MD5) {
        return find_rom_by_md5(get_buffer_md5(*source));
    } else if (by == RECOGNIZE_BY_SHA1) {
        return find_rom_by_sha1(get_buffer_sha1(*source));
    }

    return NULL;
}

static const char *find_image_in_tosec(ADF_File *adf, RecognizeBy by) {
    const char  *found_filename = NULL;
    mem_buffer_t source = mem_buffer_init();
    bool         is_ipf = adf && adf->original_file_extension && strcmpi(adf->original_file_extension, ".ipf") == 0;

    if (!adf || !adf->data || adf->filesize == 0) {
        return NULL;
    }

    if (is_ipf) {
        source = file_read_binary(adf->filename);
        found_filename = find_image_in_tosec_source(&source, by);
        mem_buffer_free(&source);

        if (found_filename) {
            return found_filename;
        }

        source = mem_buffer_borrow(adf->data, adf->filesize);
    } else {
        source = mem_buffer_borrow(adf->data, adf->filesize);
    }

    found_filename = find_image_in_tosec_source(&source, by);
    mem_buffer_free(&source);
    return found_filename;
}

// Rename file (Windows) based on TOSEC entry
int rename_adf_file(const ADF_File *adf, const char *new_adf_name) {
    if (!adf || !new_adf_name) return -1;

    // Append directory path if needed
    char directory[_MAX_PATH];
    char new_path[_MAX_PATH];
    get_file_path(adf->filename, directory);
    snprintf(new_path, sizeof(new_path), "%s%s", directory, new_adf_name);

    // check if file with new name already exists
    if (file_exists(new_path)) {
        log_message(LOG_WARNING, "File with new name already exists: %s\n", new_path);

        // If the file exists, add a number suffix to the filename
        char base_name[_MAX_PATH];

        get_file_name_without_extension(new_adf_name, base_name);
        char *extension = get_file_extension(new_adf_name);
        int   suffix = 1;
        do {
            snprintf(new_path, sizeof(new_path), "%s%s (%d)%s", directory, base_name, suffix, extension ? extension : "");
            suffix++;
        } while (file_exists(new_path) && suffix < 1000);  // Avoid infinite loop
        if (suffix == 1000) {
            log_message(LOG_ERROR, "Failed to find a unique filename for: %s\n", new_adf_name);
            return -1;
        }
        log_message(LOG_INFO, "Using new name: %s\n", new_path);
    }

    if (test_run) {
        return 0;
    }

    // Rename the file
    if (rename(adf->filename, new_path) != 0) {
        perror("Failed to rename file");
        return -1;
    }

    return 0;
}

// ADF identification function
void identify_adf_in_tosec(ADF_File *adf, RecognizeBy by, int should_rename) {
    const char *found_filename = NULL;
    // if not initialized or no database loaded, initialize
    if (!initialized || !filenames) {
        if (!tosec_init() || !tosec_load_database()) {
            printf("Can't load TOSEC database. Make sure you have put TOSEC db *.xml files in the correct directory (databases\\TOSEC).\n");
            return;
        }
    }

    // ExecutionTimer* timer_rom_find = timer_start();
    found_filename = find_image_in_tosec(adf, by);
    // timer_stop_print(timer_rom_find, "Found in");

    const char *fileName = get_last_path_component(adf->filename);

    if (found_filename) {
        char final_adf_name[_MAX_PATH];
        build_tosec_rename_filename(replace_ampersand(found_filename), adf->original_file_extension,
                                    final_adf_name, sizeof(final_adf_name));
        printf("%s => %s%s%s\n", adf->filename, C_GOOD, final_adf_name, C_RST);

        if (should_rename) {
            if (strcmp(fileName, final_adf_name) != 0) {
                if (rename_adf_file(adf, final_adf_name) == 0) {
                    if (show_verbose_messages) {
                        printf("%sRenamed file to: %s%s\n", C_GOOD, final_adf_name, C_RST);
                    }
                } else if (show_verbose_messages) {
                    printf("%sFailed to rename file.%s\n", C_BAD, C_RST);
                }
            }
        }
    } else {
        printf("%s => %snot found%s\n", adf->filename, C_BAD, C_RST);
    }
}

// ADF identification function with cache control
bool identify_adf_in_tosec_with_cache(ADF_File *adf, RecognizeBy by, int should_rename, int use_cache, int rebuild_cache, bool report_not_found) {
    const char *found_filename = NULL;
    // if not initialized or no database loaded, initialize
    if (!initialized || !filenames) {
        if (!tosec_init() || !tosec_load_database_with_cache(use_cache, rebuild_cache)) {
            printf("Can't load TOSEC database. Make sure you have put TOSEC db *.xml files in the correct directory (databases\\TOSEC).\n");
            return false;
        }
    }

    ExecutionTimer *timer_rom_find = timer_start();
    found_filename = find_image_in_tosec(adf, by);
    timer_stop_print(timer_rom_find, "Found in");

    const char *fileName = get_last_path_component(adf->filename);

    if (found_filename) {
        char final_adf_name[_MAX_PATH];
        build_tosec_rename_filename(replace_ampersand(found_filename), adf->original_file_extension,
                                    final_adf_name, sizeof(final_adf_name));

        printf("%s => %s%s%s\n", get_path_without_current_directory(adf->filename), C_GOOD, final_adf_name, C_RST);

        if (should_rename) {
            if (strcmp(fileName, final_adf_name) != 0) {
                if (rename_adf_file(adf, final_adf_name) == 0) {
                    if (show_verbose_messages) {
                        printf("%sRenamed file to: %s%s\n", C_GOOD, final_adf_name, C_RST);
                    }
                } else if (show_verbose_messages) {
                    printf("%sFailed to rename file.%s\n", C_BAD, C_RST);
                }
            }
        }
        return true;
    }

    if (report_not_found) {
        printf("%s => %snot found%s\n", get_path_without_current_directory(adf->filename), C_BAD, C_RST);
    }
    return false;
}

// Cleanup functions
void cleanup_tosec_game(tosec_game_t *game) {
    if (game && game->roms) {
        struct_vector_destroy(game->roms);
        game->roms = NULL;
    }
}
