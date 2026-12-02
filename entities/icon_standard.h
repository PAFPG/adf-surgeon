#ifndef ICON_STANDARD_H
#define ICON_STANDARD_H

#include "mem_buffer.h"

#include <stdint.h>

typedef struct
{
    uint16_t magic;
    uint16_t version;
} IconHeader;

typedef struct
{
    uint32_t next;
    int16_t  left_edge;
    int16_t  top_edge;
    int16_t  width;
    int16_t  height;
    uint16_t flags;
    uint16_t activation;
    uint16_t gadget_type;
    uint32_t gadget_render;
    uint32_t select_render;
    uint32_t gadget_text;
    int32_t  mutual_exclude;
    uint32_t special_info;
    uint16_t gadget_id;
    uint32_t user_data;
} Gadget;

typedef struct
{
    int16_t  left_edge;
    int16_t  top_edge;
    int16_t  width;
    int16_t  height;
    uint8_t  detail_pen;
    uint8_t  block_pen;
    uint32_t idcmp_flags;
    uint32_t flags;
    uint32_t first_gadget;
    uint32_t check_mark;
    uint32_t title;
    uint32_t screen;
    uint32_t bit_map;
    int16_t  min_width;
    int16_t  min_height;
    uint16_t max_width;
    uint16_t max_height;
    uint16_t type;
} NewWindow;

typedef struct
{
    NewWindow window;
    int32_t   current_x;
    int32_t   current_y;
} DrawerData;

typedef struct
{
    int16_t  left_edge;
    int16_t  top_edge;
    int16_t  width;
    int16_t  height;
    int16_t  depth;
    uint32_t image_data;
    uint8_t  plane_pick;
    uint8_t  plane_on_off;
    uint32_t next;
} Image;

typedef struct
{
    uint8_t  type;
    uint8_t  pad;
    uint32_t default_tool;
    uint32_t tool_types;
    int32_t  current_x;
    int32_t  current_y;
    uint32_t drawer_data;
    uint32_t tool_window;
    int32_t  stack_size;
} IconData;

int      parse_header(const mem_buffer_t* buffer, size_t offset, IconHeader* header);
void     parse_gadget(const mem_buffer_t* buffer, size_t offset, Gadget* gadget);
void     parse_icon_data(const mem_buffer_t* buffer, size_t offset, IconData* icon);
void     parse_drawer_data(const mem_buffer_t* buffer, size_t offset, DrawerData* drawer);
void     parse_image(const mem_buffer_t* buffer, size_t offset, Image* image);
uint8_t* read_image_data(const mem_buffer_t* buffer, size_t offset, const Image* image,
                         size_t* next_offset);
char*    read_icon_text_string(const mem_buffer_t* buffer, size_t offset, size_t* next_offset);
char**   read_icon_tool_types(const mem_buffer_t* buffer, size_t offset, int* count,
                              size_t* next_offset);
void     free_icon_tool_types(char** tool_types, int count);
void     convert_planar_to_chunky(const uint8_t* planar_data, uint8_t* chunky_data,
                                  int width, int height, int depth);

#endif