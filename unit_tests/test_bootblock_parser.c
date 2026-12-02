#include "test_bootblock_parser.h"

#include <string.h>

#include "../utils/bootblock.h"
#include "../utils/utils-file.h"
#include "minunit.h"

static const bootblock_t* find_bootblock(const struct_vector_t* bootblocks, const char* name) {
    for (size_t index = 0; index < struct_vector_size(bootblocks); index++) {
        const bootblock_t* bootblock = (const bootblock_t*)struct_vector_get(bootblocks, index);
        if (strcmp(bootblock->name, name) == 0) {
            return bootblock;
        }
    }
    return NULL;
}

static bool bootblock_has_neighbours(const struct_vector_t* bootblocks, const char* name,
                                     const char* previous_name, const char* next_name) {
    for (size_t index = 1; index + 1 < struct_vector_size(bootblocks); index++) {
        const bootblock_t* bootblock = (const bootblock_t*)struct_vector_get(bootblocks, index);
        if (strcmp(bootblock->name, name) == 0) {
            const bootblock_t* previous = (const bootblock_t*)struct_vector_get(bootblocks, index - 1);
            const bootblock_t* next = (const bootblock_t*)struct_vector_get(bootblocks, index + 1);
            return strcmp(previous_name, previous->name) == 0 && strcmp(next_name, next->name) == 0;
        }
    }
    return false;
}

static void normalize_notes(char* xml) {
    char* notes = xml;

    while ((notes = strstr(notes, "<Notes>")) != NULL) {
        char* content = strchr(notes, '>');
        char* closing_tag;

        if (!content) return;
        content++;
        closing_tag = strstr(content, "</Notes>");
        if (!closing_tag) return;

        for (char* character = content; character < closing_tag; character++) {
            if (*character == '\r' || *character == '\n') *character = ' ';
        }
        notes = closing_tag + strlen("</Notes>");
    }
}

static bool parse_and_verify_notes_records(bool expect_multiline_notes) {
    mem_buffer_t       source = file_read_binary("unit_tests/fixtures/bootblock_notes.xml");
    mem_buffer_t       xml;
    struct_vector_t*   bootblocks;
    const bootblock_t* happy_new_year;
    const bootblock_t* haze_memory_protector;
    bool               valid = false;

    if (!source.data) return false;

    xml = mem_buffer_alloc(source.size + 1);
    if (!xml.data) {
        mem_buffer_free(&source);
        return false;
    }
    memcpy(xml.data, source.data, source.size);
    xml.data[source.size] = '\0';
    xml.size = source.size;
    mem_buffer_free(&source);
    if (!expect_multiline_notes) normalize_notes((char*)xml.data);

    bootblocks = parse_bootblocks_from_xml((const char*)xml.data);
    mem_buffer_free(&xml);
    if (!bootblocks) return false;

    happy_new_year = find_bootblock(bootblocks, "Happy New Year 98 Virus");
    haze_memory_protector = find_bootblock(bootblocks, "Haze Memory Protector 1.0");
    if (happy_new_year && haze_memory_protector) {
        valid = strstr(happy_new_year->notes, "Virus Info here:") != NULL &&
                strstr(happy_new_year->notes, "https://www.vht-dk.dk/amiga/desc/txt/hny-98.htm") != NULL &&
                strstr(haze_memory_protector->notes, "Works in 1.2, 1.3 and 2.0.") != NULL &&
                strstr(haze_memory_protector->notes, "Also switches LED (Audio Filter).") != NULL &&
                (strchr(happy_new_year->notes, '\n') != NULL) == expect_multiline_notes &&
                (strchr(haze_memory_protector->notes, '\n') != NULL) == expect_multiline_notes &&
                struct_vector_size(happy_new_year->recog_tuplets) == 7 &&
                happy_new_year->crc == 0xAA4811F9 &&
                haze_memory_protector->crc == 0x0EAE5864 &&
                bootblock_has_neighbours(bootblocks, "Happy New Year 98 Virus",
                                         "Hansweihe Antivirus Bootblock", "Havne Bosse Boot 1.0") &&
                bootblock_has_neighbours(bootblocks, "Haze Memory Protector 1.0",
                                         "Megaforce Presents Scroller", "Metallians Presents Heavy Stuff Text");
    }

    cleanup_bootblocks(bootblocks);
    return valid;
}

MU_TEST(bootblock_parser_handles_multiline_notes) {
    mu_assert(parse_and_verify_notes_records(true),
              "Multiline ABR Notes records or their neighbours were not parsed");
}

MU_TEST(bootblock_parser_handles_normalized_notes) {
    mu_assert(parse_and_verify_notes_records(false),
              "Normalized ABR Notes records or their neighbours were not parsed");
}

MU_TEST_SUITE(test_suite__bootblock_parser) {
    MU_RUN_TEST(bootblock_parser_handles_multiline_notes);
    MU_RUN_TEST(bootblock_parser_handles_normalized_notes);
}