#ifndef FONT_H
#define FONT_H

#include <stddef.h>
#include <stdint.h>

#include "constants.h"
#include "../entities/mem_buffer.h"

typedef struct
{
    uint16_t y_size;
    uint8_t  style;
    uint8_t  flags;
    uint16_t x_size;
    uint16_t baseline;
    uint16_t bold_smear;
    uint8_t  lo_char;
    uint8_t  hi_char;
    uint16_t modulo;
    size_t   char_data_offset;
    size_t   char_loc_offset;
    size_t   char_space_offset;
    size_t   char_kern_offset;
    size_t   char_count;
    int      has_char_space;
    int      has_char_kern;
} FontDescriptor;

typedef struct
{
    uint16_t bit_start;
    uint16_t bit_length;
    int16_t  spacing;
    int16_t  kerning;
    int64_t  left;
} FontGlyph;

typedef struct
{
    char     name[257];
    uint16_t y_size;
    uint8_t  style;
    uint8_t  flags;
} FontContentsEntry;

const char* font_file_id_name(uint16_t file_id);
uint16_t    font_file_id(const mem_buffer_t* buffer);
int         font_is_contents(const mem_buffer_t* buffer);
int         font_parse_descriptor(const mem_buffer_t* buffer, FontDescriptor* descriptor);
int         font_build_preview(const mem_buffer_t* buffer, const FontDescriptor* descriptor,
                               const char* text, uint8_t** output, int* output_width,
                               int* output_height);
int         font_parse_contents(const mem_buffer_t* buffer, FontContentsEntry** entries,
                                size_t* entry_count);
void        font_free_contents(FontContentsEntry* entries);

#endif