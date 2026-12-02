#include "icon_newicon.h"

#include <stdlib.h>
#include <string.h>

#include "../utils/common.h"

static int decode_newicon_byte(const char* text, size_t* position) {
    unsigned char value = (unsigned char)text[*position];
    (*position)++;
    if (value >= 0x20 && value <= 0x6F) return value - 0x20;
    if (value >= 0xA1 && value <= 0xD0) return value - 0xA1 + 0x50;
    if (value >= 0xD1) return -1;
    return 0;
}

static int decode_newicon_rle(const char* text, size_t* position) {
    unsigned char value = (unsigned char)text[*position];
    (*position)++;
    return value >= 0xD1 ? (value - 0xD1 + 1) * 7 : 0;
}

static void decode_newicon_line(const char* line, uint8_t* buffer, size_t max_bits, size_t* bit_position) {
    size_t position = 0;
    size_t length = strlen(line);

    while (position < length && *bit_position < max_bits) {
        int value = decode_newicon_byte(line, &position);
        if (value == -1) {
            int zero_bits;
            position--;
            zero_bits = decode_newicon_rle(line, &position);
            if ((size_t)zero_bits > max_bits - *bit_position) {
                *bit_position = max_bits;
            } else {
                *bit_position += (size_t)zero_bits;
            }
        } else {
            int bit;
            for (bit = 6; bit >= 0 && *bit_position < max_bits; bit--) {
                if ((value >> bit) & 1) {
                    buffer[*bit_position / 8] |= (uint8_t)(1u << (7 - (*bit_position % 8)));
                }
                (*bit_position)++;
            }
        }
    }
}

int detect_newicon(char** tool_types, int count) {
    int i;
    if (!tool_types) return 0;
    for (i = 0; i < count; i++) {
        if (tool_types[i] && strncmp(tool_types[i], "IM1=", 4) == 0) return 1;
    }
    return 0;
}

NewIconImage* parse_newicon_image(char** tool_types, int count, int image_num) {
    const char*   prefix = image_num == 1 ? "IM1=" : "IM2=";
    int           start_line = -1;
    const char*   first_line;
    NewIconImage* image;
    size_t        palette_size;
    uint8_t*      palette_buffer;
    size_t        bit_position;
    int           bits_per_pixel = 1;
    size_t        image_size;
    size_t        total_bits;
    size_t        image_buffer_size;
    uint8_t*      image_buffer;
    int           i;

    if (!tool_types || count <= 0 || (image_num != 1 && image_num != 2)) return NULL;
    for (i = 0; i < count; i++) {
        if (tool_types[i] && strncmp(tool_types[i], prefix, 4) == 0) {
            start_line = i;
            break;
        }
    }
    if (start_line < 0) return NULL;

    first_line = tool_types[start_line] + 4;
    if (strlen(first_line) < 5) return NULL;
    image = (NewIconImage*)calloc(1, sizeof(NewIconImage));
    if (!image) return NULL;
    image->transparency = (uint8_t)first_line[0];
    image->width = (uint8_t)((unsigned char)first_line[1] - 0x21);
    image->height = (uint8_t)((unsigned char)first_line[2] - 0x21);
    image->num_colors = (uint16_t)(((unsigned char)first_line[3] - 0x21) * 64 +
                                   ((unsigned char)first_line[4] - 0x21));
    if (image->width == 0 || image->height == 0 || image->num_colors == 0 || image->num_colors > 256) {
        free(image);
        return NULL;
    }

    palette_size = (size_t)image->num_colors * 3;
    image->palette = (uint8_t*)calloc(palette_size, 1);
    palette_buffer = (uint8_t*)calloc(palette_size, 1);
    if (!image->palette || !palette_buffer) {
        free(palette_buffer);
        free(image->palette);
        free(image);
        return NULL;
    }
    bit_position = 0;
    decode_newicon_line(first_line + 5, palette_buffer, palette_size * 8, &bit_position);
    memcpy(image->palette, palette_buffer, palette_size);
    free(palette_buffer);

    while ((1u << bits_per_pixel) < image->num_colors) bits_per_pixel++;
    image_size = (size_t)image->width * (size_t)image->height;
    total_bits = image_size * (size_t)bits_per_pixel;
    image_buffer_size = (total_bits + 7) / 8;
    image->image_data = (uint8_t*)calloc(image_size, 1);
    image_buffer = (uint8_t*)calloc(image_buffer_size, 1);
    if (!image->image_data || !image_buffer) {
        free(image_buffer);
        free_newicon_image(image);
        return NULL;
    }

    bit_position = 0;
    for (i = start_line + 1; i < count; i++) {
        if (!tool_types[i] || strncmp(tool_types[i], prefix, 4) != 0) break;
        decode_newicon_line(tool_types[i] + 4, image_buffer, total_bits, &bit_position);
    }

    bit_position = 0;
    for (i = 0; i < (int)image_size; i++) {
        uint8_t pixel = 0;
        int     bit;
        for (bit = 0; bit < bits_per_pixel; bit++) {
            size_t byte_index = bit_position / 8;
            int    bit_index = 7 - (int)(bit_position % 8);
            if (byte_index < image_buffer_size && ((image_buffer[byte_index] >> bit_index) & 1)) {
                pixel |= (uint8_t)(1u << (bits_per_pixel - 1 - bit));
            }
            bit_position++;
        }
        image->image_data[i] = pixel;
    }
    free(image_buffer);
    return image;
}

void free_newicon_image(NewIconImage* image) {
    if (!image) return;
    free(image->palette);
    free(image->image_data);
    free(image);
}