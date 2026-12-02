#ifndef TOSEC_H
#define TOSEC_H

#include <stdbool.h>
#include <stdint.h>
#include "entities/mem_buffer.h"
#include "entities/vector.h"
#include "xml.h"
#include "adf_operations.h"

typedef enum
{
    RECOGNIZE_BY_CRC32,
    RECOGNIZE_BY_MD5,
    RECOGNIZE_BY_SHA1
} RecognizeBy;

// ROM entry structure
typedef struct
{
    char     disk_name[256];
    char     game_name[256];
    uint32_t size;
    uint32_t crc;
    char     md5[33];   // 32 chars + null terminator
    char     sha1[41];  // 40 chars + null terminator
} rom_entry_t;

// TOSEC game structure (internal use only)
typedef struct
{
    char             name[256];
    struct_vector_t* roms;  // vector of rom_entry_t
} tosec_game_t;

// Main TOSEC database functions
int    tosec_init(void);
void   tosec_cleanup(void);
int    tosec_load_database(void);
int    tosec_load_database_with_cache(int use_cache, int rebuild_cache);
size_t tosec_database_entry_count(void);

// Search functions - now return filenames instead of full ROM entries
const char* find_rom_by_crc(uint32_t crc32);
const char* find_rom_by_md5(const char* md5);
const char* find_rom_by_sha1(const char* sha1);

// Statistics functions
void get_tosec_collision_stats(size_t* md5_total, size_t* md5_coll, size_t* sha1_total, size_t* sha1_coll);

// Print functions
void print_rom(const rom_entry_t* rom);

// ADF identification function
void identify_adf_in_tosec(ADF_File* adf, RecognizeBy by, int should_rename);
bool identify_adf_in_tosec_with_cache(ADF_File* adf, RecognizeBy by, int should_rename, int use_cache, int rebuild_cache, bool report_not_found);
void sanitize_adf_output_label(const char* label, char* output, size_t output_size);
int  rename_adf_file(const ADF_File* adf, const char* new_adf_name);

// Internal functions (used during parsing)
rom_entry_t  parse_rom(xml_parser_t* parser);
tosec_game_t parse_tosec_game(xml_parser_t* parser);
void         parse_tosec_from_xml_buffer(const mem_buffer_t* xml_buffer);
void         cleanup_tosec_game(tosec_game_t* game);

#endif  // TOSEC_H
