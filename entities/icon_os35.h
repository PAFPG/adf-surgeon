#ifndef ICON_OS35_H
#define ICON_OS35_H

#include "mem_buffer.h"

#include <stdint.h>

typedef struct
{
    uint8_t  width;
    uint8_t  height;
    uint8_t  flags;
    uint8_t  aspect;
    uint16_t max_pal_bytes;
} OS35Face;

typedef struct
{
    uint8_t  transparent_color;
    uint8_t  num_colors;
    uint8_t  flags;
    uint8_t  image_format;
    uint8_t  pal_format;
    uint8_t  depth;
    uint16_t image_size;
    uint16_t pal_size;
    uint8_t* palette;
    uint8_t* image_data;
    int      width;
    int      height;
} OS35Image;

OS35Image* parse_os35_image(const mem_buffer_t* buffer, size_t offset, size_t limit,
                            const OS35Face* face, size_t* next_offset);
int        parse_os35_extension(const mem_buffer_t* buffer, size_t offset,
                                OS35Image* images[2], int* image_count);
void       free_os35_image(OS35Image* image);

#endif