#ifndef KEYMAP_H
#define KEYMAP_H

#include <stddef.h>
#include <stdint.h>

#include "entities/mem_buffer.h"

#define KEYMAP_QUALIFIER_SHIFT 0x01
#define KEYMAP_QUALIFIER_ALT 0x02
#define KEYMAP_QUALIFIER_CTRL 0x04

#define KEYMAP_MAPPING_CHAR 0
#define KEYMAP_MAPPING_STRING 1
#define KEYMAP_MAPPING_DEAD 2

#define KEYMAP_OK 0
#define KEYMAP_INVALID -1
#define KEYMAP_ALLOCATION -2

typedef struct
{
    uint8_t raw_code;
    uint8_t qualifiers;
    uint8_t kind;
    uint8_t dead_index;
    uint8_t dead_factor;
    const uint8_t* bytes;
    size_t byte_count;
} keymap_mapping_t;

typedef int (*keymap_mapping_callback_t)(const keymap_mapping_t* mapping, void* context);

int keymap_for_each_mapping(const mem_buffer_t* input,
                            keymap_mapping_callback_t callback, void* context);

#endif  // KEYMAP_H