#include "font.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "logs.h"

#define FONT_ENTRY_NAME_SIZE 256
#define FONT_ENTRY_SIZE (FONT_ENTRY_NAME_SIZE + 4)
#define FONT_DATA_OFFSET 32
#define FONT_TEXTFONT_MIN_SIZE (FONT_DATA_OFFSET + 110)

#define ERRORLEVEL_OK 0
#define ERRORLEVEL_BAD_PARAMS 9000
#define ERRORLEVEL_COMMAND_ERROR 9006
#define ERRORLEVEL_READ_ERROR 9008

static uint16_t read_be16(const uint8_t* data) {
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t read_be32(const uint8_t* data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

static int require_buffer_range(const mem_buffer_t* buffer, size_t offset, size_t size,
                                const char* part) {
    if (buffer && offset <= buffer->size && size <= buffer->size - offset) {
        return ERRORLEVEL_OK;
    }
    log_message(LOG_ERROR, "truncated Amiga font while reading %s\n", part);
    return ERRORLEVEL_READ_ERROR;
}

static int require_font_data_range(size_t font_data_size, size_t offset, size_t size,
                                   const char* part) {
    if (offset <= font_data_size && size <= font_data_size - offset) {
        return ERRORLEVEL_OK;
    }
    log_message(LOG_ERROR, "invalid Amiga font offset for %s\n", part);
    return ERRORLEVEL_READ_ERROR;
}

const char* font_file_id_name(uint16_t file_id) {
    switch (file_id) {
        case 0x0F00:
            return "FontContents";
        case 0x0F02:
            return "TFontContents";
        case 0x0F03:
            return "Scalable";
        default:
            return "Unknown";
    }
}

uint16_t font_file_id(const mem_buffer_t* buffer) {
    if (!buffer || buffer->size < 2) return 0;
    return read_be16(buffer->data);
}

int font_is_contents(const mem_buffer_t* buffer) {
    uint16_t file_id = font_file_id(buffer);
    return file_id == 0x0F00 || file_id == 0x0F02 || file_id == 0x0F03;
}

int font_parse_descriptor(const mem_buffer_t* buffer, FontDescriptor* descriptor) {
    const uint8_t* data;
    size_t         font_data_size;
    uint32_t       char_data;
    uint32_t       char_loc;
    uint32_t       char_space;
    uint32_t       char_kern;
    size_t         bitmap_size;
    int            errorlevel;

    errorlevel = require_buffer_range(buffer, 0, FONT_TEXTFONT_MIN_SIZE, "TextFont header");
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;

    data = buffer->data + FONT_DATA_OFFSET;
    font_data_size = buffer->size - FONT_DATA_OFFSET;
    descriptor->y_size = read_be16(data + 78);
    descriptor->style = data[80];
    descriptor->flags = data[81];
    descriptor->x_size = read_be16(data + 82);
    descriptor->baseline = read_be16(data + 84);
    descriptor->bold_smear = read_be16(data + 86);
    descriptor->lo_char = data[90];
    descriptor->hi_char = data[91];
    char_data = read_be32(data + 92);
    descriptor->modulo = read_be16(data + 96);
    char_loc = read_be32(data + 98);
    char_space = read_be32(data + 102);
    char_kern = read_be32(data + 106);

    if (descriptor->y_size == 0 || descriptor->modulo == 0 || descriptor->hi_char < descriptor->lo_char) {
        log_message(LOG_ERROR, "invalid TextFont dimensions or character range\n");
        return ERRORLEVEL_READ_ERROR;
    }

    descriptor->char_count = (size_t)descriptor->hi_char - descriptor->lo_char + 2;
    if (descriptor->char_count > SIZE_MAX / 4 ||
        descriptor->char_count > SIZE_MAX / 2 ||
        (size_t)descriptor->modulo > SIZE_MAX / descriptor->y_size) {
        log_message(LOG_ERROR, "invalid TextFont table size\n");
        return ERRORLEVEL_READ_ERROR;
    }

    bitmap_size = (size_t)descriptor->modulo * descriptor->y_size;
    errorlevel = require_font_data_range(font_data_size, char_data, bitmap_size, "character bitmap");
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    errorlevel = require_font_data_range(font_data_size, char_loc, descriptor->char_count * 4,
                                         "character locations");
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    if (char_space != 0) {
        errorlevel = require_font_data_range(font_data_size, char_space, descriptor->char_count * 2,
                                             "character spacing");
        if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    }
    if (char_kern != 0) {
        errorlevel = require_font_data_range(font_data_size, char_kern, descriptor->char_count * 2,
                                             "character kerning");
        if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    }

    descriptor->char_data_offset = FONT_DATA_OFFSET + char_data;
    descriptor->char_loc_offset = FONT_DATA_OFFSET + char_loc;
    descriptor->char_space_offset = FONT_DATA_OFFSET + char_space;
    descriptor->char_kern_offset = FONT_DATA_OFFSET + char_kern;
    descriptor->has_char_space = char_space != 0;
    descriptor->has_char_kern = char_kern != 0;
    return ERRORLEVEL_OK;
}

static int load_font_glyph(const mem_buffer_t* buffer, const FontDescriptor* descriptor,
                           uint8_t character, FontGlyph* glyph) {
    size_t char_index;
    size_t char_loc_offset;
    size_t row_bits;

    if (character < descriptor->lo_char || character > descriptor->hi_char) {
        log_message(LOG_ERROR, "character ASCII %u is outside the font range %u-%u\n",
                    character, descriptor->lo_char, descriptor->hi_char);
        return ERRORLEVEL_READ_ERROR;
    }

    char_index = (size_t)character - descriptor->lo_char;
    char_loc_offset = descriptor->char_loc_offset + char_index * 4;
    glyph->bit_start = read_be16(buffer->data + char_loc_offset);
    glyph->bit_length = read_be16(buffer->data + char_loc_offset + 2);
    glyph->spacing = descriptor->has_char_space
                         ? (int16_t)read_be16(buffer->data + descriptor->char_space_offset + char_index * 2)
                         : (int16_t)glyph->bit_length;
    glyph->kerning = descriptor->has_char_kern
                         ? (int16_t)read_be16(buffer->data + descriptor->char_kern_offset + char_index * 2)
                         : 0;
    row_bits = (size_t)descriptor->modulo * 8;
    if ((size_t)glyph->bit_start > row_bits || glyph->bit_length > row_bits - glyph->bit_start) {
        log_message(LOG_ERROR, "invalid bitmap dimensions for character ASCII %u\n", character);
        return ERRORLEVEL_READ_ERROR;
    }
    return ERRORLEVEL_OK;
}

int font_build_preview(const mem_buffer_t* buffer, const FontDescriptor* descriptor,
                       const char* text, uint8_t** output, int* output_width,
                       int* output_height) {
    FontGlyph* glyphs = NULL;
    uint8_t*   image = NULL;
    size_t     text_length;
    size_t     glyph_index;
    int64_t    cursor = 0;
    int64_t    min_x = INT64_MAX;
    int64_t    max_x = INT64_MIN;
    int64_t    preview_width;
    size_t     image_size;
    int        errorlevel = ERRORLEVEL_OK;

    *output = NULL;
    *output_width = 0;
    *output_height = 0;
    text_length = strlen(text);
    if (text_length == 0) {
        log_message(LOG_ERROR, "text to render cannot be empty\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    if (text_length > SIZE_MAX / sizeof(*glyphs)) {
        log_message(LOG_ERROR, "text to render is too long\n");
        return ERRORLEVEL_BAD_PARAMS;
    }
    glyphs = (FontGlyph*)calloc(text_length, sizeof(*glyphs));
    if (!glyphs) {
        log_message(LOG_ERROR, "unable to allocate font glyphs\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }

    for (glyph_index = 0; glyph_index < text_length; glyph_index++) {
        int64_t right;
        errorlevel = load_font_glyph(buffer, descriptor, (uint8_t)text[glyph_index],
                                     &glyphs[glyph_index]);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        glyphs[glyph_index].left = cursor + glyphs[glyph_index].kerning;
        right = glyphs[glyph_index].left + glyphs[glyph_index].bit_length;
        if (glyphs[glyph_index].left < min_x) min_x = glyphs[glyph_index].left;
        if (right > max_x) max_x = right;
        cursor += glyphs[glyph_index].spacing;
    }

    preview_width = max_x - min_x;
    if (preview_width <= 0 || preview_width > INT_MAX) {
        log_message(LOG_ERROR, "invalid font preview dimensions\n");
        errorlevel = ERRORLEVEL_READ_ERROR;
        goto cleanup;
    }
    if ((size_t)preview_width > SIZE_MAX / descriptor->y_size) {
        log_message(LOG_ERROR, "font preview is too large\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    image_size = (size_t)preview_width * descriptor->y_size;
    image = (uint8_t*)calloc(image_size, 1);
    if (!image) {
        log_message(LOG_ERROR, "unable to allocate font preview\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    for (glyph_index = 0; glyph_index < text_length; glyph_index++) {
        int x_offset = (int)(glyphs[glyph_index].left - min_x);
        int row;
        for (row = 0; row < descriptor->y_size; row++) {
            const uint8_t* bitmap_row = buffer->data + descriptor->char_data_offset +
                                        (size_t)row * descriptor->modulo;
            uint16_t column;
            for (column = 0; column < glyphs[glyph_index].bit_length; column++) {
                size_t bit_offset = (size_t)glyphs[glyph_index].bit_start + column;
                if ((bitmap_row[bit_offset / 8] >> (7 - (bit_offset % 8))) & 1) {
                    image[(size_t)row * (size_t)preview_width + x_offset + column] = 1;
                }
            }
        }
    }

    *output = image;
    *output_width = (int)preview_width;
    *output_height = descriptor->y_size;
    image = NULL;

cleanup:
    if (image) free(image);
    if (glyphs) free(glyphs);
    return errorlevel;
}

int font_parse_contents(const mem_buffer_t* buffer, FontContentsEntry** entries,
                        size_t* entry_count) {
    uint16_t           file_id;
    uint16_t           count;
    size_t             expected_size;
    size_t             entry_index;
    FontContentsEntry* result;
    int                errorlevel;

    *entries = NULL;
    *entry_count = 0;
    errorlevel = require_buffer_range(buffer, 0, 4, "FontContents header");
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    file_id = font_file_id(buffer);
    count = read_be16(buffer->data + 2);
    if (!font_is_contents(buffer)) {
        log_message(LOG_ERROR, "unsupported Amiga font file ID 0x%04X\n", file_id);
        return ERRORLEVEL_READ_ERROR;
    }
    if ((size_t)count > (SIZE_MAX - 4) / FONT_ENTRY_SIZE) {
        log_message(LOG_ERROR, "invalid number of FontContents entries\n");
        return ERRORLEVEL_READ_ERROR;
    }
    expected_size = 4 + (size_t)count * FONT_ENTRY_SIZE;
    errorlevel = require_buffer_range(buffer, 0, expected_size, "FontContents entries");
    if (errorlevel != ERRORLEVEL_OK) return errorlevel;
    if (count == 0) {
        log_message(LOG_ERROR, "FontContents file has no entries\n");
        return ERRORLEVEL_READ_ERROR;
    }

    result = (FontContentsEntry*)calloc(count, sizeof(*result));
    if (!result) {
        log_message(LOG_ERROR, "unable to allocate FontContents entries\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }
    for (entry_index = 0; entry_index < count; entry_index++) {
        const uint8_t* entry = buffer->data + 4 + entry_index * FONT_ENTRY_SIZE;
        memcpy(result[entry_index].name, entry, FONT_ENTRY_NAME_SIZE);
        result[entry_index].name[FONT_ENTRY_NAME_SIZE] = '\0';
        result[entry_index].y_size = read_be16(entry + FONT_ENTRY_NAME_SIZE);
        result[entry_index].style = entry[FONT_ENTRY_NAME_SIZE + 2];
        result[entry_index].flags = entry[FONT_ENTRY_NAME_SIZE + 3];
    }
    *entries = result;
    *entry_count = count;
    return ERRORLEVEL_OK;
}

void font_free_contents(FontContentsEntry* entries) {
    free(entries);
}