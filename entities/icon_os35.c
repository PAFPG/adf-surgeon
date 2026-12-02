#include "icon_os35.h"

#include <string.h>
#include <stdlib.h>

#include "../utils/common.h"
#include "../utils/utils.h"

static int can_read_at(const mem_buffer_t* buffer, size_t offset, size_t size, size_t limit) {
    return buffer && offset <= limit && limit <= buffer->size && size <= limit - offset;
}

static int read_chunk_header(const mem_buffer_t* buffer, size_t offset,
                             char* chunk_id, uint32_t* size) {
    if (!can_read_at(buffer, offset, 8, buffer ? buffer->size : 0)) return 0;
    memcpy(chunk_id, buffer->data + offset, 4);
    chunk_id[4] = '\0';
    *size = swap_uint32_ptr_endian(buffer->data + offset + 4);
    return 1;
}

static int parse_os35_face(const mem_buffer_t* buffer, size_t offset, size_t limit,
                           OS35Face* face) {
    if (!can_read_at(buffer, offset, 6, limit)) return 0;
    face->width = buffer->data[offset];
    face->height = buffer->data[offset + 1];
    face->flags = buffer->data[offset + 2];
    face->aspect = buffer->data[offset + 3];
    face->max_pal_bytes = swap_uint16_ptr_endian(buffer->data + offset + 4);
    return 1;
}

static void decompress_rle_palette(const uint8_t* compressed, uint8_t* decompressed,
                                   size_t compressed_size, size_t expected_size) {
    size_t input = 0;
    size_t output = 0;
    while (input < compressed_size && output < expected_size) {
        int8_t control = (int8_t)compressed[input++];
        if (control >= 0) {
            size_t count = (size_t)control + 1;
            while (count-- > 0 && input < compressed_size && output < expected_size) {
                decompressed[output++] = compressed[input++];
            }
        } else if (control != -128 && input < compressed_size) {
            size_t  count = (size_t)(1 - control);
            uint8_t value = compressed[input++];
            while (count-- > 0 && output < expected_size) decompressed[output++] = value;
        }
    }
}

static int read_bits_msb(const uint8_t* data, size_t bit_position, size_t bit_count,
                         size_t total_bits, uint32_t* value) {
    size_t bit;

    if (!data || !value || bit_count == 0 || bit_count > 32 || bit_position > total_bits ||
        bit_count > total_bits - bit_position) {
        return 0;
    }
    *value = 0;
    for (bit = 0; bit < bit_count; bit++) {
        size_t current_bit = bit_position + bit;
        *value = (*value << 1) |
                 ((data[current_bit / 8] >> (7 - (current_bit % 8))) & 1u);
    }
    return 1;
}

static void decompress_rle_image(const uint8_t* compressed, uint8_t* decompressed,
                                 size_t compressed_size, size_t expected_size, int depth) {
    size_t bit_position = 0;
    size_t total_bits;
    size_t output_position = 0;

    if (!compressed || !decompressed || compressed_size > SIZE_MAX / 8 || depth <= 0 || depth > 8) {
        return;
    }
    total_bits = compressed_size * 8;
    while (output_position < expected_size && bit_position + 8 <= total_bits) {
        uint32_t control;
        if (!read_bits_msb(compressed, bit_position, 8, total_bits, &control)) break;
        bit_position += 8;
        if (control < 128) {
            size_t count = (size_t)control + 1;
            while (count-- > 0 && output_position < expected_size) {
                uint32_t pixel;
                if (!read_bits_msb(compressed, bit_position, (size_t)depth, total_bits, &pixel)) return;
                bit_position += (size_t)depth;
                decompressed[output_position++] = (uint8_t)pixel;
            }
        } else if (control > 128) {
            size_t   count = 257u - (size_t)control;
            uint32_t pixel;
            if (!read_bits_msb(compressed, bit_position, (size_t)depth, total_bits, &pixel)) break;
            bit_position += (size_t)depth;
            while (count-- > 0 && output_position < expected_size) {
                decompressed[output_position++] = (uint8_t)pixel;
            }
        }
    }
}

OS35Image* parse_os35_image(const mem_buffer_t* buffer, size_t offset, size_t limit,
                            const OS35Face* face, size_t* next_offset) {
    OS35Image* image;
    uint8_t*   raw_image;
    size_t     image_size;
    size_t     palette_size;
    size_t     image_offset;
    size_t     palette_offset;

    if (!face || !next_offset || !can_read_at(buffer, offset, 10, limit)) return NULL;
    image = (OS35Image*)calloc(1, sizeof(OS35Image));
    if (!image) return NULL;
    image->transparent_color = buffer->data[offset];
    image->num_colors = (uint8_t)(buffer->data[offset + 1] + 1);
    image->flags = buffer->data[offset + 2];
    image->image_format = buffer->data[offset + 3];
    image->pal_format = buffer->data[offset + 4];
    image->depth = buffer->data[offset + 5];
    image->image_size = (uint16_t)(swap_uint16_ptr_endian(buffer->data + offset + 6) + 1);
    image->pal_size = (uint16_t)(swap_uint16_ptr_endian(buffer->data + offset + 8) + 1);
    image->width = face->width + 1;
    image->height = face->height + 1;
    image_size = image->image_size;
    palette_size = (size_t)image->num_colors * 3;
    image_offset = offset + 10;

    if (image->width <= 0 || image->height <= 0 ||
        !can_read_at(buffer, image_offset, image_size, limit)) {
        free(image);
        return NULL;
    }
    raw_image = (uint8_t*)malloc(image_size);
    image->image_data = (uint8_t*)calloc((size_t)image->width * (size_t)image->height, 1);
    if (!raw_image || !image->image_data) {
        free(raw_image);
        free_os35_image(image);
        return NULL;
    }
    memcpy(raw_image, buffer->data + image_offset, image_size);
    if (image->image_format == 1) {
        decompress_rle_image(raw_image, image->image_data, image_size,
                             (size_t)image->width * (size_t)image->height, image->depth);
    } else {
        size_t copy_size = image_size < (size_t)image->width * (size_t)image->height
                               ? image_size
                               : (size_t)image->width * (size_t)image->height;
        memcpy(image->image_data, raw_image, copy_size);
    }
    free(raw_image);

    palette_offset = image_offset + image_size;
    if ((image->flags & 0x02) == 0) {
        *next_offset = palette_offset;
        return image;
    }
    if (!can_read_at(buffer, palette_offset, image->pal_size, limit)) {
        free_os35_image(image);
        return NULL;
    }
    raw_image = (uint8_t*)malloc(image->pal_size);
    image->palette = (uint8_t*)calloc(palette_size, 1);
    if (!raw_image || !image->palette) {
        free(raw_image);
        free_os35_image(image);
        return NULL;
    }
    memcpy(raw_image, buffer->data + palette_offset, image->pal_size);
    if (image->pal_format == 1) {
        decompress_rle_palette(raw_image, image->palette, image->pal_size, palette_size);
    } else {
        size_t copy_size = image->pal_size < palette_size ? image->pal_size : palette_size;
        memcpy(image->palette, raw_image, copy_size);
    }
    free(raw_image);
    *next_offset = palette_offset + image->pal_size;
    return image;
}

int parse_os35_extension(const mem_buffer_t* buffer, size_t offset,
                         OS35Image* images[2], int* image_count) {
    size_t   extension_start = 0;
    uint32_t form_size;
    size_t   end;
    size_t   position;
    char     form[5] = {0};
    char     icon_id[5] = {0};
    OS35Face face = {0};
    int      found = 0;
    int      padding;

    if (!buffer || !images || !image_count) return 0;
    images[0] = NULL;
    images[1] = NULL;
    *image_count = 0;
    if (offset > buffer->size) return 0;
    for (padding = 0; padding <= 7 && (size_t)padding <= buffer->size - offset; padding++) {
        extension_start = offset + (size_t)padding;
        if (!can_read_at(buffer, extension_start, 12, buffer->size)) continue;
        memcpy(form, buffer->data + extension_start, 4);
        form_size = swap_uint32_ptr_endian(buffer->data + extension_start + 4);
        memcpy(icon_id, buffer->data + extension_start + 8, 4);
        if (memcmp(form, "FORM", 4) == 0 && memcmp(icon_id, "ICON", 4) == 0 &&
            form_size <= buffer->size - extension_start - 8) {
            found = 1;
            break;
        }
    }
    if (!found) return 0;
    end = extension_start + 8 + form_size;
    if (end > buffer->size) return 0;

    position = extension_start + 12;
    while (position <= end && 8 <= end - position) {
        char     chunk_id[5] = {0};
        uint32_t chunk_size;
        size_t   payload_end;
        size_t   payload_start;
        size_t   image_next_offset;

        if (!read_chunk_header(buffer, position, chunk_id, &chunk_size) ||
            chunk_size > SIZE_MAX - (position + 8)) break;
        payload_start = position + 8;
        payload_end = payload_start + chunk_size;
        if (payload_end > end) break;
        if (strcmp(chunk_id, "FACE") == 0) {
            parse_os35_face(buffer, payload_start, payload_end, &face);
        } else if (strcmp(chunk_id, "IMAG") == 0 && *image_count < 2) {
            images[*image_count] = parse_os35_image(buffer, payload_start, payload_end,
                                                    &face, &image_next_offset);
            if (images[*image_count]) (*image_count)++;
        }
        position = payload_end;
        if ((chunk_size & 1) && position < end) position++;
    }
    return 1;
}

void free_os35_image(OS35Image* image) {
    if (!image) return;
    free(image->palette);
    free(image->image_data);
    free(image);
}