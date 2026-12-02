#include "xml.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>

// Initialize XML parser
xml_parser_t xml_parser_init(const char* xml_content) {
    xml_parser_t parser = {0};
    parser.xml = xml_content;
    parser.pos = 0;
    parser.len = strlen(xml_content);
    return parser;
}

// Initialize XML parser from a byte buffer with an explicit length.
xml_parser_t xml_parser_init_with_buffer(const mem_buffer_t* buffer) {
    xml_parser_t parser = {0};
    if (!buffer) return parser;

    parser.xml = (const char*)buffer->data;
    parser.pos = 0;
    parser.len = buffer->size;
    return parser;
}

// Skip whitespace in XML
void xml_skip_whitespace(xml_parser_t* parser) {
    while (parser->pos < parser->len &&
           (parser->xml[parser->pos] == ' ' ||
            parser->xml[parser->pos] == '\t' ||
            parser->xml[parser->pos] == '\n' ||
            parser->xml[parser->pos] == '\r')) {
        parser->pos++;
    }
}

// Find opening tag
int xml_find_opening_tag(xml_parser_t* parser, const char* tag_name) {
    xml_skip_whitespace(parser);

    char search_pattern[256];
    snprintf(search_pattern, sizeof(search_pattern), "<%s", tag_name);

    const char* found = strstr(parser->xml + parser->pos, search_pattern);
    if (!found) return 0;

    // Verify it's a complete tag name match
    const char* after_tag = found + strlen(search_pattern);
    if (*after_tag != '>' && *after_tag != ' ' && *after_tag != '\t' &&
        *after_tag != '\n' && *after_tag != '\r' && *after_tag != '/') {
        return 0;
    }

    parser->pos = found - parser->xml;
    return 1;
}

// Extract attribute value from tag
int xml_extract_attribute(xml_parser_t* parser, const char* attr_name, char* buffer, size_t buffer_size) {
    // Find current tag boundaries
    const char* tag_start = parser->xml + parser->pos;
    const char* tag_end = strchr(tag_start, '>');
    if (!tag_end) return 0;

    // Look for attribute within tag
    char attr_pattern[256];
    snprintf(attr_pattern, sizeof(attr_pattern), "%s=\"", attr_name);

    const char* attr_start = strstr(tag_start, attr_pattern);
    if (!attr_start || attr_start > tag_end) return 0;

    // Extract value
    const char* value_start = attr_start + strlen(attr_pattern);
    const char* value_end = strchr(value_start, '"');
    if (!value_end || value_end > tag_end) return 0;

    size_t value_len = value_end - value_start;
    if (value_len >= buffer_size) value_len = buffer_size - 1;

    strncpy(buffer, value_start, value_len);
    buffer[value_len] = '\0';

    return 1;
}

// Extract text content between opening and closing tags
int xml_extract_text_content(xml_parser_t* parser, const char* tag_name, char* buffer, size_t buffer_size) {
    size_t saved_pos = parser->pos;

    if (!xml_find_opening_tag(parser, tag_name)) {
        parser->pos = saved_pos;
        return 0;
    }

    // Skip to end of opening tag
    const char* content_start = strchr(parser->xml + parser->pos, '>');
    if (!content_start) {
        parser->pos = saved_pos;
        return 0;
    }
    content_start++;

    // Find closing tag
    char closing_tag[256];
    snprintf(closing_tag, sizeof(closing_tag), "</%s>", tag_name);

    const char* content_end = strstr(content_start, closing_tag);
    if (!content_end) {
        parser->pos = saved_pos;
        return 0;
    }

    // Extract content
    size_t content_len = content_end - content_start;
    if (content_len >= buffer_size) content_len = buffer_size - 1;

    strncpy(buffer, content_start, content_len);
    buffer[content_len] = '\0';

    // Update parser position
    parser->pos = content_end - parser->xml + strlen(closing_tag);
    return 1;
}

void xml_decode_entities(char* value) {
    struct XmlEntity
    {
        const char* encoded;
        char        decoded;
    };
    static const struct XmlEntity entities[] = {
      {"&quot;", '"'}, {"&apos;", '\''}, {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}};
    char* read = value;
    char* write = value;

    if (!value) return;
    while (*read) {
        size_t index;
        int    replaced = 0;
        for (index = 0; index < sizeof(entities) / sizeof(entities[0]); ++index) {
            size_t length = strlen(entities[index].encoded);
            if (strncmp(read, entities[index].encoded, length) == 0) {
                *write++ = entities[index].decoded;
                read += length;
                replaced = 1;
                break;
            }
        }
        if (!replaced) *write++ = *read++;
    }
    *write = '\0';
}

void xml_write_escaped(FILE* file, const char* value) {
    const unsigned char* cursor = (const unsigned char*)value;
    if (!file || !value) return;
    while (*cursor) {
        switch (*cursor) {
            case '&':
                fputs("&amp;", file);
                break;
            case '<':
                fputs("&lt;", file);
                break;
            case '>':
                fputs("&gt;", file);
                break;
            case '"':
                fputs("&quot;", file);
                break;
            case '\'':
                fputs("&apos;", file);
                break;
            default:
                fputc(*cursor, file);
                break;
        }
        ++cursor;
    }
}
