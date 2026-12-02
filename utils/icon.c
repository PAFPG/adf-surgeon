#include "icon.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "logs.h"

static int require_bytes(const mem_buffer_t* buffer, size_t offset, size_t size,
                         const char* part) {
    if (buffer && offset <= buffer->size && size <= buffer->size - offset) {
        return ICON_PARSE_OK;
    }
    log_message(LOG_ERROR, "truncated Amiga icon while reading %s\n", part);
    return ICON_PARSE_INVALID;
}

static int parse_standard_image(const mem_buffer_t* buffer, size_t* offset,
                                Image* image, uint8_t** chunky_data, int image_number) {
    size_t   pixel_count;
    uint8_t* planar_data;

    if (image->width <= 0 || image->height <= 0 || image->depth <= 0) {
        log_message(LOG_ERROR, "invalid dimensions in Amiga icon image %d\n", image_number);
        return ICON_PARSE_INVALID;
    }
    if ((size_t)image->width > SIZE_MAX / (size_t)image->height) {
        log_message(LOG_ERROR, "icon image %d is too large\n", image_number);
        return ICON_PARSE_INVALID;
    }
    pixel_count = (size_t)image->width * (size_t)image->height;
    planar_data = read_image_data(buffer, *offset, image, offset);
    *chunky_data = (uint8_t*)malloc(pixel_count);
    if (!planar_data || !*chunky_data) {
        free(planar_data);
        free(*chunky_data);
        *chunky_data = NULL;
        log_message(LOG_ERROR, "unable to allocate Amiga icon image %d\n", image_number);
        return ICON_PARSE_ALLOCATION;
    }
    convert_planar_to_chunky(planar_data, *chunky_data, image->width, image->height, image->depth);
    free(planar_data);
    return ICON_PARSE_OK;
}

IconParseResult icon_parse_document(const mem_buffer_t* buffer, IconDocument* document) {
    size_t offset = 0;
    int    image_number;
    int    result;

    if (!document) return ICON_PARSE_INVALID;
    memset(document, 0, sizeof(*document));
    if (!parse_header(buffer, offset, &document->header)) {
        log_message(LOG_ERROR, "invalid Amiga icon magic\n");
        return ICON_PARSE_INVALID;
    }
    offset += 4;
    result = require_bytes(buffer, offset, 44 + 30, "icon header");
    if (result != ICON_PARSE_OK) return (IconParseResult)result;
    parse_gadget(buffer, offset, &document->gadget);
    offset += 44;
    parse_icon_data(buffer, offset, &document->icon);
    offset += 30;

    if (document->icon.drawer_data) {
        result = require_bytes(buffer, offset, 56, "drawer data");
        if (result != ICON_PARSE_OK) goto cleanup;
        parse_drawer_data(buffer, offset, &document->drawer);
        document->has_drawer = 1;
        offset += 56;
    }

    document->standard_count = document->gadget.select_render ? 2 : 1;
    for (image_number = 1; image_number <= document->standard_count; image_number++) {
        Image* image = &document->standard_images[image_number - 1];
        result = require_bytes(buffer, offset, 20, "image descriptor");
        if (result != ICON_PARSE_OK) goto cleanup;
        parse_image(buffer, offset, image);
        offset += 20;
        result = parse_standard_image(buffer, &offset, image,
                                      &document->standard_data[image_number - 1], image_number);
        if (result != ICON_PARSE_OK) goto cleanup;
    }

    if (document->icon.default_tool) {
        document->default_tool = read_icon_text_string(buffer, offset, &offset);
    }
    if (document->icon.tool_types) {
        document->tool_types = read_icon_tool_types(buffer, offset,
                                                    &document->tool_type_count, &offset);
        if (document->tool_types && detect_newicon(document->tool_types, document->tool_type_count)) {
            for (image_number = 1; image_number <= 2; image_number++) {
                document->newicon_images[image_number - 1] =
                    parse_newicon_image(document->tool_types, document->tool_type_count, image_number);
            }
        }
    }
    if (document->icon.tool_window) {
        document->tool_window = read_icon_text_string(buffer, offset, &offset);
    }

    parse_os35_extension(buffer, offset, document->os35_images, &document->os35_count);
    return ICON_PARSE_OK;

cleanup:
    icon_document_free(document);
    return (IconParseResult)result;
}

void icon_document_free(IconDocument* document) {
    int image_number;

    if (!document) return;
    for (image_number = 0; image_number < 2; image_number++) {
        if (document->standard_data[image_number]) free(document->standard_data[image_number]);
        free_newicon_image(document->newicon_images[image_number]);
        free_os35_image(document->os35_images[image_number]);
    }
    if (document->default_tool) free(document->default_tool);
    if (document->tool_window) free(document->tool_window);
    free_icon_tool_types(document->tool_types, document->tool_type_count);
    memset(document, 0, sizeof(*document));
}