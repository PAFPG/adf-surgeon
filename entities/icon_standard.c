#include "icon_standard.h"

#include <stdint.h>
#include <stdlib.h>

#include "../utils/common.h"
#include "../utils/utils.h"

static int can_read_at(const mem_buffer_t* buffer, size_t offset, size_t size) {
    return buffer && offset <= buffer->size && size <= buffer->size - offset;
}

int parse_header(const mem_buffer_t* buffer, size_t offset, IconHeader* header) {
    if (!header || !can_read_at(buffer, offset, 4)) return 0;
    header->magic = swap_uint16_ptr_endian(buffer->data + offset);
    header->version = swap_uint16_ptr_endian(buffer->data + offset + 2);
    return header->magic == 0xE310;
}

void parse_gadget(const mem_buffer_t* buffer, size_t offset, Gadget* gadget) {
    gadget->next = swap_uint32_ptr_endian(buffer->data + offset);
    gadget->left_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 4);
    gadget->top_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 6);
    gadget->width = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 8);
    gadget->height = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 10);
    gadget->flags = swap_uint16_ptr_endian(buffer->data + offset + 12);
    gadget->activation = swap_uint16_ptr_endian(buffer->data + offset + 14);
    gadget->gadget_type = swap_uint16_ptr_endian(buffer->data + offset + 16);
    gadget->gadget_render = swap_uint32_ptr_endian(buffer->data + offset + 18);
    gadget->select_render = swap_uint32_ptr_endian(buffer->data + offset + 22);
    gadget->gadget_text = swap_uint32_ptr_endian(buffer->data + offset + 26);
    gadget->mutual_exclude = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 30);
    gadget->special_info = swap_uint32_ptr_endian(buffer->data + offset + 34);
    gadget->gadget_id = swap_uint16_ptr_endian(buffer->data + offset + 38);
    gadget->user_data = swap_uint32_ptr_endian(buffer->data + offset + 40);
}

void parse_icon_data(const mem_buffer_t* buffer, size_t offset, IconData* icon) {
    icon->type = buffer->data[offset];
    icon->pad = buffer->data[offset + 1];
    icon->default_tool = swap_uint32_ptr_endian(buffer->data + offset + 2);
    icon->tool_types = swap_uint32_ptr_endian(buffer->data + offset + 6);
    icon->current_x = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 10);
    icon->current_y = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 14);
    icon->drawer_data = swap_uint32_ptr_endian(buffer->data + offset + 18);
    icon->tool_window = swap_uint32_ptr_endian(buffer->data + offset + 22);
    icon->stack_size = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 26);
}

void parse_drawer_data(const mem_buffer_t* buffer, size_t offset, DrawerData* drawer) {
    drawer->window.left_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset);
    drawer->window.top_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 2);
    drawer->window.width = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 4);
    drawer->window.height = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 6);
    drawer->window.detail_pen = buffer->data[offset + 8];
    drawer->window.block_pen = buffer->data[offset + 9];
    drawer->window.idcmp_flags = swap_uint32_ptr_endian(buffer->data + offset + 10);
    drawer->window.flags = swap_uint32_ptr_endian(buffer->data + offset + 14);
    drawer->window.first_gadget = swap_uint32_ptr_endian(buffer->data + offset + 18);
    drawer->window.check_mark = swap_uint32_ptr_endian(buffer->data + offset + 22);
    drawer->window.title = swap_uint32_ptr_endian(buffer->data + offset + 26);
    drawer->window.screen = swap_uint32_ptr_endian(buffer->data + offset + 30);
    drawer->window.bit_map = swap_uint32_ptr_endian(buffer->data + offset + 34);
    drawer->window.min_width = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 38);
    drawer->window.min_height = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 40);
    drawer->window.max_width = swap_uint16_ptr_endian(buffer->data + offset + 42);
    drawer->window.max_height = swap_uint16_ptr_endian(buffer->data + offset + 44);
    drawer->window.type = swap_uint16_ptr_endian(buffer->data + offset + 46);
    drawer->current_x = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 48);
    drawer->current_y = (int32_t)swap_uint32_ptr_endian(buffer->data + offset + 52);
}

void parse_image(const mem_buffer_t* buffer, size_t offset, Image* image) {
    image->left_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset);
    image->top_edge = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 2);
    image->width = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 4);
    image->height = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 6);
    image->depth = (int16_t)swap_uint16_ptr_endian(buffer->data + offset + 8);
    image->image_data = swap_uint32_ptr_endian(buffer->data + offset + 10);
    image->plane_pick = buffer->data[offset + 14];
    image->plane_on_off = buffer->data[offset + 15];
    image->next = swap_uint32_ptr_endian(buffer->data + offset + 16);
}

static int image_data_size(const Image* image, size_t* size) {
    size_t width_bytes;
    size_t plane_size;

    if (!image || !size || image->width <= 0 || image->height <= 0 || image->depth <= 0) return 0;
    width_bytes = (((size_t)image->width + 15) / 16) * 2;
    if (width_bytes > SIZE_MAX / (size_t)image->height) return 0;
    plane_size = width_bytes * (size_t)image->height;
    if (plane_size > SIZE_MAX / (size_t)image->depth) return 0;
    *size = plane_size * (size_t)image->depth;
    return *size > 0;
}

uint8_t* read_image_data(const mem_buffer_t* buffer, size_t offset, const Image* image,
                         size_t* next_offset) {
    size_t   size;
    uint8_t* data;

    if (!next_offset || !image_data_size(image, &size) || !can_read_at(buffer, offset, size)) {
        return NULL;
    }
    data = (uint8_t*)malloc(size);
    if (!data) return NULL;
    memcpy(data, buffer->data + offset, size);
    *next_offset = offset + size;
    return data;
}

char* read_icon_text_string(const mem_buffer_t* buffer, size_t offset, size_t* next_offset) {
    uint32_t size;
    char*    text;

    if (!next_offset || !can_read_at(buffer, offset, 4)) return NULL;
    size = swap_uint32_ptr_endian(buffer->data + offset);
    if (size == 0 || size > 65536 || !can_read_at(buffer, offset + 4, size)) return NULL;

    text = (char*)malloc(size);
    if (!text) return NULL;
    memcpy(text, buffer->data + offset + 4, size);
    text[size - 1] = '\0';
    *next_offset = offset + 4 + size;
    return text;
}

char** read_icon_tool_types(const mem_buffer_t* buffer, size_t offset, int* count,
                            size_t* next_offset) {
    uint32_t encoded_count;
    char**   tool_types;
    size_t   current_offset;
    int      i;

    if (!count || !next_offset || !can_read_at(buffer, offset, 4)) return NULL;
    *count = 0;
    encoded_count = swap_uint32_ptr_endian(buffer->data + offset);
    if (encoded_count < 4 || (encoded_count % 4) != 0 || encoded_count > 4004) return NULL;

    *count = (int)(encoded_count / 4) - 1;
    if (*count <= 0) {
        *count = 0;
        return NULL;
    }

    tool_types = (char**)calloc((size_t)*count, sizeof(char*));
    if (!tool_types) {
        *count = 0;
        return NULL;
    }

    current_offset = offset + 4;
    for (i = 0; i < *count; i++) {
        tool_types[i] = read_icon_text_string(buffer, current_offset, &current_offset);
        if (!tool_types[i]) {
            free_icon_tool_types(tool_types, i);
            *count = 0;
            return NULL;
        }
    }
    *next_offset = current_offset;
    return tool_types;
}

void free_icon_tool_types(char** tool_types, int count) {
    int i;

    if (!tool_types) return;
    for (i = 0; i < count; i++) free(tool_types[i]);
    free(tool_types);
}

void convert_planar_to_chunky(const uint8_t* planar_data, uint8_t* chunky_data,
                              int width, int height, int depth) {
    size_t width_bytes;
    size_t plane_size;
    int    y;
    int    x;

    if (!planar_data || !chunky_data || width <= 0 || height <= 0 || depth <= 0) return;
    width_bytes = (((size_t)width + 15) / 16) * 2;
    plane_size = width_bytes * (size_t)height;
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            uint8_t pixel = 0;
            size_t  byte_offset = (size_t)y * width_bytes + (size_t)(x / 8);
            int     bit_offset = 7 - (x % 8);
            int     plane;

            for (plane = 0; plane < depth && plane < 8; plane++) {
                uint8_t byte = planar_data[(size_t)plane * plane_size + byte_offset];
                pixel |= (uint8_t)(((byte >> bit_offset) & 1) << plane);
            }
            chunky_data[(size_t)y * (size_t)width + (size_t)x] = pixel;
        }
    }
}