#ifndef LZX_H
#define LZX_H

#include <stdint.h>
#include <stddef.h>

#include "../../entities/mem_buffer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------- */
/* Archive metadata */

#define LZX_FILENAME_CAPACITY 256
#define LZX_COMMENT_CAPACITY 256

typedef struct
{
    char     filename[LZX_FILENAME_CAPACITY];
    char     comment[LZX_COMMENT_CAPACITY];
    uint32_t unpacked_size;
    uint32_t packed_size;
    uint32_t date;
    uint32_t data_crc;
    uint32_t header_crc;
    uint8_t  attributes;
    uint8_t  reserved_1;
    uint8_t  machine_type;
    uint8_t  pack_mode;
    uint8_t  flags;
    uint8_t  reserved_2;
    uint8_t  comment_length;
    uint8_t  extract_version;
    uint8_t  reserved_3;
    uint8_t  reserved_4;
    uint8_t  filename_length;
} LzxEntryInfo;

/* ---------------------------------------------------------------------- */
/* Main API functions */

/**
 * Parse all Archive_Header records without extracting payloads.
 *
 * The returned array is owned by the caller and must be released with
 * lzx_free_entries().
 */
uint16_t lzx_list_entries(const mem_buffer_t* input,
                          LzxEntryInfo** entries, size_t* entry_count);

void lzx_free_entries(LzxEntryInfo* entries);

uint16_t lzx_decode_year(uint32_t packed_date);

/**
 * Extract one archive member by its zero-based entry index.
 */
uint16_t lzx_extract_entry(const mem_buffer_t* input, size_t entry_index,
                           mem_buffer_t* output);

/**
 * Extract all files from LZX archive
 *
 * @param input LZX archive bytes
 * @param output Receives an owning buffer; the caller frees it with mem_buffer_free()
 * @return 0 on success, non-zero on error
 */
uint16_t extract_lzx(const mem_buffer_t* input, mem_buffer_t* output);

/**
 * Display information about LZX archive contents
 *
 * @param input LZX archive bytes
 * @return 0 on success, non-zero on error
 */
uint16_t info_lzx(const mem_buffer_t* input);

#ifdef __cplusplus
}
#endif

#endif /* LZX_H */