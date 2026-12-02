#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/color.h"
#include "../utils/common.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/keymap.h"
#include "../utils/logs.h"
#include "../utils/utils-file.h"
#include "show_format.h"

#define CMD_KEYMAP "keymap"
#define CMD_KEYMAP_PARAMS "<keymap-file|adf> [keymap-path]"
#define CMD_KEYMAP_PARAMS_VALUES                          \
    "  keymap-file = path to an Amiga HUNK keymap file\n" \
    "  adf = ADF image containing a keymap file\n"        \
    "  keymap-path = Amiga path to the keymap file inside the ADF\n"
#define CMD_KEYMAP_DESC "Display key mappings from an Amiga keymap file or an ADF image"
#define CMD_KEYMAP_EXAMPLE                                             \
    "  show keymap usa1 = display mappings from a local keymap file\n" \
    "  show keymap disk.adf devs/keymaps/usa = display a keymap stored in an ADF\n"

typedef struct
{
    uint8_t          raw_code;
    keymap_mapping_t seen[8];
    uint8_t          seen_bytes[8];
    size_t           seen_count;
    size_t           raw_width;
    size_t           key_width;
    size_t           value_width;
    int              render;
} KeymapPrintContext;

static const char* keymap_key_name(uint8_t raw_code, char* buffer, size_t buffer_size) {
    static const char* numbers = "1234567890";
    static const char* top_row = "QWERTYUIOP[]";
    static const char* home_row = "ASDFGHJKL;'";
    static const char* bottom_row = "ZXCVBNM,./";

    if (raw_code >= 0x01 && raw_code <= 0x0A) {
        snprintf(buffer, buffer_size, "%c", numbers[raw_code - 0x01]);
        return buffer;
    }
    if (raw_code >= 0x10 && raw_code <= 0x1B) {
        snprintf(buffer, buffer_size, "%c", top_row[raw_code - 0x10]);
        return buffer;
    }
    if (raw_code >= 0x20 && raw_code <= 0x2A) {
        snprintf(buffer, buffer_size, "%c", home_row[raw_code - 0x20]);
        return buffer;
    }
    if (raw_code >= 0x31 && raw_code <= 0x3A) {
        snprintf(buffer, buffer_size, "%c", bottom_row[raw_code - 0x31]);
        return buffer;
    }
    if (raw_code >= 0x50 && raw_code <= 0x59) {
        snprintf(buffer, buffer_size, "F%u", (unsigned)(raw_code - 0x4F));
        return buffer;
    }

    switch (raw_code) {
        case 0x00:
            return "`";
        case 0x0B:
            return "-";
        case 0x0C:
            return "=";
        case 0x0D:
            return "\\";
        case 0x0F:
            return "Numpad 0";
        case 0x1D:
        case 0x1E:
        case 0x1F:
            snprintf(buffer, buffer_size, "Numpad %u", (unsigned)(raw_code - 0x1C));
            return buffer;
        case 0x2D:
        case 0x2E:
        case 0x2F:
            snprintf(buffer, buffer_size, "Numpad %u", (unsigned)(raw_code - 0x29));
            return buffer;
        case 0x30:
            return "<";
        case 0x3C:
            return "Numpad .";
        case 0x3D:
        case 0x3E:
        case 0x3F:
            snprintf(buffer, buffer_size, "Numpad %u", (unsigned)(raw_code - 0x36));
            return buffer;
        case 0x40:
            return "Space";
        case 0x41:
            return "Backspace";
        case 0x42:
            return "Tab";
        case 0x43:
            return "Numpad Enter";
        case 0x44:
            return "Return";
        case 0x45:
            return "Esc";
        case 0x46:
            return "Delete";
        case 0x4A:
            return "Numpad -";
        case 0x4B:
            return "Numpad +";
        case 0x4C:
            return "Left";
        case 0x4D:
            return "Right";
        case 0x4E:
            return "Down";
        case 0x4F:
            return "Up";
        case 0x5F:
            return "Help";
        case 0x60:
            return "Left Shift";
        case 0x61:
            return "Right Shift";
        case 0x62:
            return "Caps Lock";
        case 0x63:
            return "Ctrl";
        case 0x64:
            return "Left Alt";
        case 0x65:
            return "Right Alt";
        case 0x66:
            return "Left Amiga";
        case 0x67:
            return "Right Amiga";
        default:
            snprintf(buffer, buffer_size, "Raw 0x%02X", raw_code);
            return buffer;
    }
}

static int keymap_mapping_equal(const keymap_mapping_t* left, const keymap_mapping_t* right) {
    if (left->kind != right->kind || left->byte_count != right->byte_count ||
        left->dead_index != right->dead_index || left->dead_factor != right->dead_factor) {
        return 0;
    }
    return left->byte_count == 0 || memcmp(left->bytes, right->bytes, left->byte_count) == 0;
}

static void keymap_reset_context(KeymapPrintContext* context) {
    context->raw_code = 0xFF;
    context->seen_count = 0;
}

static void keymap_mapping_label(const keymap_mapping_t* mapping, char* buffer, size_t buffer_size) {
    char        key_name_buffer[32];
    const char* key_name = keymap_key_name(mapping->raw_code, key_name_buffer,
                                           sizeof(key_name_buffer));

    snprintf(buffer, buffer_size, "%s%s%s%s",
             mapping->qualifiers & KEYMAP_QUALIFIER_CTRL ? "Ctrl+" : "",
             mapping->qualifiers & KEYMAP_QUALIFIER_ALT ? "Alt+" : "",
             mapping->qualifiers & KEYMAP_QUALIFIER_SHIFT ? "Shift+" : "", key_name);
}

static int keymap_visible_byte_count(const keymap_mapping_t* mapping, size_t* byte_count) {
    *byte_count = mapping->byte_count;
    if (mapping->kind == KEYMAP_MAPPING_STRING) {
        while (*byte_count > 0 &&
               (mapping->bytes[*byte_count - 1] == '\r' ||
                mapping->bytes[*byte_count - 1] == '\n')) {
            (*byte_count)--;
        }
        if (*byte_count == 0) return 0;
    }
    return 1;
}

static size_t keymap_byte_display_length(uint8_t value) {
    if (value >= 0x20 && value <= 0x7E) return 1;
    if (value == '\t') return 5;
    return 4;
}

static size_t keymap_mapping_display_length(const keymap_mapping_t* mapping,
                                            size_t                  byte_count) {
    size_t length = 0;
    size_t index;

    if (mapping->kind == KEYMAP_MAPPING_DEAD) {
        char dead_text[64];
        int  dead_length = snprintf(dead_text, sizeof(dead_text), "DEAD(%u,factor=%u)",
                                    mapping->dead_index, mapping->dead_factor);
        return dead_length > 0 ? (size_t)dead_length : 0;
    }
    for (index = 0; index < byte_count; index++) {
        length += keymap_byte_display_length(mapping->bytes[index]);
    }
    return length;
}

static void keymap_print_padding(size_t width, size_t length) {
    if (length < width) printf("%*s", (int)(width - length), "");
}

static void keymap_print_bytes(const keymap_mapping_t* mapping, size_t byte_count) {
    size_t index;
    for (index = 0; index < byte_count; index++) {
        uint8_t value = mapping->bytes[index];
        if (value == ' ') {
            fputc(' ', stdout);
        } else if (value >= 0x20 && value <= 0x7E) {
            fputc(value, stdout);
        } else if (value == '\t') {
            fputs("<TAB>", stdout);
        } else if (value == '\n') {
            fputs("<LF>", stdout);
        } else if (value == '\r') {
            fputs("<CR>", stdout);
        } else {
            fprintf(stdout, "\\x%02X", value);
        }
    }
}

static int print_keymap_mapping(const keymap_mapping_t* mapping, void* context) {
    KeymapPrintContext* print_context = (KeymapPrintContext*)context;
    char                raw_code[8];
    char                label[64];
    size_t              index;
    size_t              byte_count;
    size_t              value_length;

    if (mapping->raw_code != print_context->raw_code) {
        print_context->raw_code = mapping->raw_code;
        print_context->seen_count = 0;
    }
    for (index = 0; index < print_context->seen_count; index++) {
        if (keymap_mapping_equal(&print_context->seen[index], mapping)) return 0;
    }
    if (print_context->seen_count < sizeof(print_context->seen) / sizeof(print_context->seen[0])) {
        size_t seen_index = print_context->seen_count++;
        print_context->seen[seen_index] = *mapping;
        if (mapping->byte_count == 1) {
            print_context->seen_bytes[seen_index] = mapping->bytes[0];
            print_context->seen[seen_index].bytes = &print_context->seen_bytes[seen_index];
        }
    }

    if (!keymap_visible_byte_count(mapping, &byte_count)) return 0;
    snprintf(raw_code, sizeof(raw_code), "0x%02X", mapping->raw_code);
    keymap_mapping_label(mapping, label, sizeof(label));
    value_length = keymap_mapping_display_length(mapping, byte_count);

    if (!print_context->render) {
        if (strlen(raw_code) > print_context->raw_width) {
            print_context->raw_width = strlen(raw_code);
        }
        if (strlen(label) > print_context->key_width) print_context->key_width = strlen(label);
        if (value_length > print_context->value_width) print_context->value_width = value_length;
        return 0;
    }

    printf("%s%-*s%s%s%s%-*s%s%s%s", C_DEF, (int)print_context->raw_width, raw_code,
           C_UN, DIR_SEPARATOR, C_RST, (int)print_context->key_width, label,
           C_UN, DIR_SEPARATOR, C_RST);
    if (mapping->kind == KEYMAP_MAPPING_DEAD) {
        printf("DEAD(%u,factor=%u)", mapping->dead_index, mapping->dead_factor);
    } else {
        keymap_print_bytes(mapping, byte_count);
    }
    keymap_print_padding(print_context->value_width, value_length);
    printf("%s\n", C_RST);
    return 0;
}

static void keymap_print_table_header(const KeymapPrintContext* context) {
    printf("%s%-*s%s%s%s%-*s%s%s%s%-*s%s\n", C_DEF, (int)context->raw_width,
           "raw_code", C_UN, DIR_SEPARATOR, C_RST, (int)context->key_width, "key",
           C_UN, DIR_SEPARATOR, C_RST, (int)context->value_width, "value", C_RST);
    printf("%s%.*s%s%.*s%s%.*s%s\n", C_UN, (int)context->raw_width, MARK_TABLE_LINE,
           ROW_SEPARATOR, (int)context->key_width, MARK_TABLE_LINE, ROW_SEPARATOR,
           (int)context->value_width, MARK_TABLE_LINE, C_RST);
}

static int execute(int params_count, char* params[]) {
    mem_buffer_t       source = mem_buffer_init();
    ADF_File*          adf = NULL;
    const char*        source_path;
    const char*        keymap_path;
    KeymapPrintContext print_context = {0};
    int                errorlevel;

    errorlevel = validate_show_format_args(&params_count, params);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_param_count_full(params_count, 3, CMD_KEYMAP, CMD_KEYMAP_PARAMS,
                                           CMD_KEYMAP_PARAMS_VALUES, CMD_KEYMAP_DESC,
                                           CMD_KEYMAP_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    source_path = params[2];
    if (is_file_extension_handled_by_image_read(get_file_extension(source_path))) {
        if (params_count != 4) {
            print_command_usage_full(params[0], CMD_KEYMAP, CMD_KEYMAP_PARAMS,
                                     CMD_KEYMAP_PARAMS_VALUES, CMD_KEYMAP_DESC,
                                     CMD_KEYMAP_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        keymap_path = params[3];
        adf = image_read(source_path);
        errorlevel = validate_adf(adf, (char*)source_path);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
        if (get_file_to_mem_buffer(adf, (char*)keymap_path, &source) != FN_OK ||
            !source.data || source.size == 0) {
            log_message(LOG_ERROR, "keymap file not found in ADF %s: %s\n",
                        source_path, keymap_path);
            errorlevel = ERRORLEVEL_READ_ERROR;
            goto cleanup;
        }
    } else {
        if (params_count != 3) {
            print_command_usage_full(params[0], CMD_KEYMAP, CMD_KEYMAP_PARAMS,
                                     CMD_KEYMAP_PARAMS_VALUES, CMD_KEYMAP_DESC,
                                     CMD_KEYMAP_EXAMPLE);
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        keymap_path = source_path;
        source = file_read_binary(keymap_path);
        if (!source.data || source.size == 0) {
            log_message(LOG_ERROR, "unable to read keymap file %s\n", keymap_path);
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
    }

    print_context.raw_width = strlen("raw_code");
    print_context.key_width = strlen("key");
    print_context.value_width = strlen("value");
    keymap_reset_context(&print_context);
    errorlevel = keymap_for_each_mapping(&source, print_keymap_mapping, &print_context);
    if (errorlevel == KEYMAP_OK) {
        keymap_print_table_header(&print_context);
        keymap_reset_context(&print_context);
        print_context.render = 1;
        errorlevel = keymap_for_each_mapping(&source, print_keymap_mapping, &print_context);
    }
    if (errorlevel == KEYMAP_INVALID) {
        log_message(LOG_ERROR, "invalid keymap file %s\n", keymap_path);
        errorlevel = ERRORLEVEL_READ_ERROR;
    } else if (errorlevel == KEYMAP_ALLOCATION) {
        log_message(LOG_ERROR, "unable to allocate keymap parser memory\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    } else if (errorlevel != KEYMAP_OK) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    mem_buffer_free(&source);
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(keymap, KEYMAP, 2, true, "show");