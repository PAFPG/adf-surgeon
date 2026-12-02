#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bootblock.h"
#include "xml.h"
#include "entities/vector.h"
#include "utils-file.h"
#include "utils.h"
#include "globals.h"
#include "hashes/crc32.h"
#include "logs.h"

/*
    s:Standard
    u:Utility
    v:Virus
    g:Boot Game
    bl:Boot loader
    l:Logo
    i:Bootintro
    p:Copy protection
    xc:X-Copy Bootblock
    sc:Scroller
    bm:Boot Menu
    rs:RAM Switch
    vfm:Virus Free Message
    ds:Demoscene
    ga:Game
*/

static bool      initialized = false;
struct_vector_t* bootblocks = NULL;
void             init(void);

// Parse recognition array into tuplets
struct_vector_t* parse_recognition_array(const char* recog_string) {
    struct_vector_t* tuplets = struct_vector_create(sizeof(recognition_tuplet_t));
    if (!tuplets) return NULL;

    if (!recog_string || strlen(recog_string) == 0) {
        return tuplets;
    }

    char* work_string = strdup(recog_string);
    char* token = strtok(work_string, ",");

    vector_t numbers;
    vector_init(&numbers);

    // Parse all numbers
    while (token) {
        int num = atoi(token);
        vector_push(&numbers, (uint32_t)num);
        token = strtok(NULL, ",");
    }

    // Convert to position-value pairs
    for (size_t i = 0; i < numbers.size - 1; i += 2) {
        recognition_tuplet_t tuplet = {
          .position = (int)vector_get(&numbers, i),
          .value = (int)vector_get(&numbers, i + 1)};
        struct_vector_push(tuplets, &tuplet);
    }

    vector_cleanup(&numbers);
    free(work_string);
    return tuplets;
}

// Parse bootblock from XML
bootblock_t parse_bootblock(xml_parser_t* parser) {
    bootblock_t bb = {0};
    bb.recog_tuplets = struct_vector_create(sizeof(recognition_tuplet_t));

    if (!xml_find_opening_tag(parser, "Bootblock")) {
        return bb;
    }

    // Find the content between <Bootblock> and </Bootblock>
    const char* content_start = strchr(parser->xml + parser->pos, '>');
    if (!content_start) return bb;
    content_start++;

    const char* content_end = strstr(content_start, "</Bootblock>");
    if (!content_end) return bb;

    // Create substring for this bootblock
    size_t content_len = content_end - content_start;
    char*  content = malloc(content_len + 1);
    strncpy(content, content_start, content_len);
    content[content_len] = '\0';

    xml_parser_t sub_parser = xml_parser_init(content);

    // Parse fields
    xml_extract_text_content(&sub_parser, "Name", bb.name, sizeof(bb.name));
    // use replace_ampersands to convert &amp; back to &, replace_ampersand returns static buffer, we need to copy it
    strncpy(bb.name, replace_ampersand(bb.name), sizeof(bb.name) - 1);

    char recog_str[1024] = {0};
    sub_parser.pos = 0;
    if (xml_extract_text_content(&sub_parser, "Recog", recog_str, sizeof(recog_str))) {
        struct_vector_destroy(bb.recog_tuplets);
        bb.recog_tuplets = parse_recognition_array(recog_str);
    }

    char class_str[16] = {0};
    sub_parser.pos = 0;
    if (xml_extract_text_content(&sub_parser, "Class", class_str, sizeof(class_str))) {
        // class is now a string to accommodate multi-character classes like "bl", "xc", etc.
        strncpy(bb.class, class_str, sizeof(bb.class) - 1);
    }

    char kickstart_str[16] = {0};
    sub_parser.pos = 0;
    // KS has max length of 5 characters + null terminator
    if (xml_extract_text_content(&sub_parser, "KS", kickstart_str, sizeof(kickstart_str))) {
        strncpy(bb.kickstart, kickstart_str, sizeof(bb.kickstart) - 1);
    }

    char notes_str[256] = {0};
    sub_parser.pos = 0;
    if (xml_extract_text_content(&sub_parser, "Notes", notes_str, sizeof(notes_str))) {
        strncpy(bb.notes, notes_str, sizeof(bb.notes) - 1);
    }

    char bootable_str[16] = {0};
    sub_parser.pos = 0;
    if (xml_extract_text_content(&sub_parser, "Bootable", bootable_str, sizeof(bootable_str))) {
        bb.bootable = (strcmp(bootable_str, "True") == 0 || strcmp(bootable_str, "Y") == 0) ? 1 : 0;
    }

    char crc_str[9] = {0};
    sub_parser.pos = 0;
    if (xml_extract_text_content(&sub_parser, "CRC", crc_str, sizeof(crc_str))) {
        bb.crc = safe_hex8_to_uint32(crc_str);
        bb.has_crc = 1;
    } else {
        bb.has_crc = 0;
    }

    free(content);

    // Update main parser position
    parser->pos = content_end - parser->xml + strlen("</Bootblock>");

    return bb;
}

// Parse bootblocks from XML string
struct_vector_t* parse_bootblocks_from_xml(const char* xml_content) {
    struct_vector_t* bootblocks = struct_vector_create(sizeof(bootblock_t));
    if (!bootblocks) return NULL;

    xml_parser_t parser = xml_parser_init(xml_content);

    while (parser.pos < parser.len) {
        xml_skip_whitespace(&parser);
        if (parser.pos >= parser.len) break;

        if (xml_find_opening_tag(&parser, "Bootblock")) {
            parser.pos -= 10;  // Back up to include '<'
            bootblock_t bb = parse_bootblock(&parser);
            if (strlen(bb.name) > 0) {
                struct_vector_push(bootblocks, &bb);
            }
        } else {
            parser.pos++;
        }
    }

    return bootblocks;
}

// Print functions
void print_bootblock(const bootblock_t* bb) {
    printf("Bootblock:\n");
    printf("  Name: %s\n", bb->name);
    printf("  Class: %s\n", bb->class);
    printf("  KS: %s\n", bb->kickstart);
    printf("  Bootable: %s\n", bb->bootable ? "True" : "False");
    printf("  CRC: %08X\n", bb->crc);
    printf("  Recognition tuplets (%zu):\n", struct_vector_size(bb->recog_tuplets));

    for (size_t i = 0; i < struct_vector_size(bb->recog_tuplets); i++) {
        const recognition_tuplet_t* tuplet = (const recognition_tuplet_t*)struct_vector_get(bb->recog_tuplets, i);
        printf("    Position: %d, Value: %d\n", tuplet->position, tuplet->value);
    }
    printf("\n");
}

// Cleanup functions
void cleanup_bootblock(bootblock_t* bb) {
    if (bb->recog_tuplets) {
        struct_vector_destroy(bb->recog_tuplets);
        bb->recog_tuplets = NULL;
    }
}

void cleanup_bootblocks(struct_vector_t* bootblocks) {
    if (!bootblocks) return;

    for (size_t i = 0; i < struct_vector_size(bootblocks); i++) {
        bootblock_t* bb = (bootblock_t*)struct_vector_get(bootblocks, i);
        cleanup_bootblock(bb);
    }
    struct_vector_destroy(bootblocks);
}

const bootblock_t* bootblock_find_by_crc(uint32_t crc) {
    for (size_t i = 0; i < struct_vector_size(bootblocks); i++) {
        const bootblock_t* bb = (const bootblock_t*)struct_vector_get(bootblocks, i);
        if (bb->crc == crc) {
            return bb;
        }
    }
    return NULL;
}

const bootblock_t* identify_bootblock_by_crc32(const uint8_t* buffer) {
    if (!buffer) {
        return NULL;
    }

    // Calculate CRC32 of the buffer
    uint32_t crc32 = calculate_crc32(mem_buffer_borrow((uint8_t*)buffer, 1024));  // Assuming buffer is 1024 bytes

    return bootblock_find_by_crc(crc32);
}

static int get_bootblock_database_path(char* path, size_t path_size) {
    char directory[_MAX_PATH];
    return get_module_directory(directory, sizeof(directory)) &&
           join_path(path, path_size, directory, "brainfile.xml", '/');
}

void init() {
    initialized = true;
    char        db_path[_MAX_PATH];
    char        module_db_path[_MAX_PATH];
    const char* exe_directory = get_exe_directory();
    if (!get_bootblock_database_path(module_db_path, sizeof(module_db_path)) ||
        !file_exists(module_db_path)) {
        if (!join_path(db_path, sizeof(db_path), exe_directory, "databases/ABR/brainfile.xml", '/') ||
            !file_exists(db_path)) return;
    } else {
        snprintf(db_path, sizeof(db_path), "%s", module_db_path);
    }

    if (debug) {
        printf("Using bootblock database: %s\n", db_path);
    }

    mem_buffer_t xml_buffer = file_read_binary(db_path);
    if (!xml_buffer.data || xml_buffer.size == 0) {
        if (debug) {
            log_message(LOG_ERROR, "Could not read brainfile.xml\n");
        }
        mem_buffer_free(&xml_buffer);
        return;
    }

    ExecutionTimer* timer_db_loading = timer_start_print_debug("Loading ABR bootblocks database...");

    // Initialize the global static variable at runtime
    mem_buffer_t xml_string = mem_buffer_alloc(xml_buffer.size + 1);
    if (!xml_string.data) {
        mem_buffer_free(&xml_buffer);
        return;
    }
    memcpy(xml_string.data, xml_buffer.data, xml_buffer.size);
    xml_string.data[xml_buffer.size] = '\0';
    bootblocks = parse_bootblocks_from_xml((const char*)xml_string.data);
    mem_buffer_free(&xml_string);

    if (struct_vector_size(bootblocks) == 0) {
        if (debug) {
            log_message(LOG_ERROR, "Could not load any bootblocks from brainfile.xml\n");
        }
        mem_buffer_free(&xml_buffer);
        return;
    }

    if (debug) {
        timer_stop_print_time_only(timer_db_loading);
        printf("Bootblocks loaded: %zu\n", struct_vector_size(bootblocks));
    }

    mem_buffer_free(&xml_buffer);
}

// Identify bootblock by matching all tuplets against a buffer
const bootblock_t* identify_bootblock_by_recog(const uint8_t* buffer) {
    for (size_t i = 0; i < struct_vector_size(bootblocks); i++) {
        const bootblock_t* bb = (const bootblock_t*)struct_vector_get(bootblocks, i);
        int                all_match = 1;

        for (size_t j = 0; j < struct_vector_size(bb->recog_tuplets); j++) {
            const recognition_tuplet_t* tuplet = (const recognition_tuplet_t*)struct_vector_get(bb->recog_tuplets, j);
            int                         pos = tuplet->position;
            int                         val = tuplet->value;

            if (pos < 0 || pos >= 1024) {
                all_match = 0;
                break;
            }
            if (buffer[pos] != (uint8_t)val) {
                all_match = 0;
                break;
            }
        }

        if (all_match && struct_vector_size(bb->recog_tuplets) > 0) {
            return bb;
        }
    }
    return NULL;
}

const BootBlockRecognitionResult identify_bootblock_from_adf(ADF_File* adf) {
    // return recognition mode in structure
    BootBlockRecognitionResult result = {
      .bootblock = NULL,
      .recognized_by = RECOGNIZED_BY_UNRECOGNIZED};

    if (!initialized && struct_vector_size(bootblocks) == 0) {
        init();
    }
    if (struct_vector_size(bootblocks) == 0) {
        return result;
    }

    if (!adf || !adf->data || adf->num_sectors < 2) {
        return result;
    }

    // Identify bootblock by matching all tuplets against the ADF data
    const bootblock_t* bb = identify_bootblock_by_crc32(adf->data);
    if (!bb) {
        bb = identify_bootblock_by_recog(adf->data);
        if (bb) {
            result.bootblock = bb;
            result.recognized_by = RECOGNIZED_BY_RECOG;
        } else {
            // No bootblock recognized
            result.bootblock = NULL;
            result.recognized_by = RECOGNIZED_BY_UNRECOGNIZED;
            return result;
        }
    } else {
        result.bootblock = bb;
        result.recognized_by = RECOGNIZED_BY_CRC32;
    }

    return result;
}

size_t bootblock_database_entry_count(void) {
    if (!initialized) {
        init();
    }
    return struct_vector_size(bootblocks);
}

void free_bootblock_identifiers() {
    cleanup_bootblocks(bootblocks);
    bootblocks = NULL;
}
