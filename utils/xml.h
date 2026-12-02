#ifndef XML_H
#define XML_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "entities/mem_buffer.h"

// XML parser state
typedef struct
{
    const char* xml;
    size_t      pos;
    size_t      len;
} xml_parser_t;

// XML parser functions
xml_parser_t xml_parser_init(const char* xml_content);
xml_parser_t xml_parser_init_with_buffer(const mem_buffer_t* buffer);
void         xml_skip_whitespace(xml_parser_t* parser);
int          xml_find_opening_tag(xml_parser_t* parser, const char* tag_name);
int          xml_extract_attribute(xml_parser_t* parser, const char* attr_name, char* buffer, size_t buffer_size);
int          xml_extract_text_content(xml_parser_t* parser, const char* tag_name, char* buffer, size_t buffer_size);
void         xml_decode_entities(char* value);
void         xml_write_escaped(FILE* file, const char* value);

#endif  // XML_H
