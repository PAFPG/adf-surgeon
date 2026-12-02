#ifndef ICON_H
#define ICON_H

#include <stdint.h>

#include "../entities/icon_newicon.h"
#include "../entities/icon_os35.h"
#include "../entities/icon_standard.h"

typedef enum
{
    ICON_PARSE_OK = 0,
    ICON_PARSE_INVALID = 1,
    ICON_PARSE_ALLOCATION = 2
} IconParseResult;

typedef struct
{
    IconHeader    header;
    Gadget        gadget;
    IconData      icon;
    DrawerData    drawer;
    int           has_drawer;
    Image         standard_images[2];
    uint8_t*      standard_data[2];
    int           standard_count;
    char*         default_tool;
    char**        tool_types;
    int           tool_type_count;
    char*         tool_window;
    NewIconImage* newicon_images[2];
    OS35Image*    os35_images[2];
    int           os35_count;
} IconDocument;

IconParseResult icon_parse_document(const mem_buffer_t* buffer, IconDocument* document);
void            icon_document_free(IconDocument* document);

#endif