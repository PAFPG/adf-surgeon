#ifndef BOOTBLOCK_H
#define BOOTBLOCK_H

#include <stdint.h>
#include "entities/vector.h"
#include "xml.h"
#include "adf_operations.h"
#include "globals.h"

#define RECOGNIZED_BY_UNRECOGNIZED 0
#define RECOGNIZED_BY_RECOG 1
#define RECOGNIZED_BY_CRC32 2

// Position-value tuplet for bootblock recognition
typedef struct
{
    int position;
    int value;
} recognition_tuplet_t;

// Bootblock structure with fixed-size strings
typedef struct
{
    char             name[256];
    struct_vector_t* recog_tuplets;  // vector of recognition_tuplet_t
    char class[4];
    char     kickstart[6];
    int      bootable;
    char     notes[256];
    uint32_t crc;
    int      has_crc;  // Indicates if CRC is defined
} bootblock_t;

typedef struct
{
    const bootblock_t* bootblock;
    int                recognized_by;
} BootBlockRecognitionResult;

// Bootblock functions
struct_vector_t* parse_recognition_array(const char* recog_string);
bootblock_t      parse_bootblock(xml_parser_t* parser);
struct_vector_t* parse_bootblocks_from_xml(const char* xml_content);
void             print_bootblock(const bootblock_t* bb);
void             cleanup_bootblock(bootblock_t* bb);
void             cleanup_bootblocks(struct_vector_t* bootblocks);

// Function to identify bootblock from ADF
const BootBlockRecognitionResult identify_bootblock_from_adf(ADF_File* adf);
size_t                           bootblock_database_entry_count(void);
extern void                      free_bootblock_identifiers();

#endif  // BOOTBLOCK_H
