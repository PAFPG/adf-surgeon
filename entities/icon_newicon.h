#ifndef ICON_NEWICON_H
#define ICON_NEWICON_H

#include <stdint.h>

typedef struct
{
    uint8_t  transparency;
    uint8_t  width;
    uint8_t  height;
    uint16_t num_colors;
    uint8_t* palette;
    uint8_t* image_data;
} NewIconImage;

int           detect_newicon(char** tool_types, int count);
NewIconImage* parse_newicon_image(char** tool_types, int count, int image_num);
void          free_newicon_image(NewIconImage* image);

#endif