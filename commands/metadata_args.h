#ifndef METADATA_ARGS_H
#define METADATA_ARGS_H

#include "command.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"

static inline int validate_metadata_image(ADF_File* adf, char* name, bool writing_entry) {
    int status = validate_dos_adf(adf, name, false);
    if (status != ERRORLEVEL_OK) return status;
    if (!adf->bitmap_block) {
        log_message(LOG_ERROR, "Filesystem bitmap not found.\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }
    if (writing_entry && adf->is_dirc) {
        log_message(LOG_ERROR, "Editing entries on directory-cache filesystems is not supported.\n");
        return ERRORLEVEL_COMMAND_ERROR;
    }
    return ERRORLEVEL_OK;
}

static inline int parse_metadata_sector(char** params, int* count, const char* option, int* sector, bool* present) {
    char* text = NULL;
    *present = parse_string_argument(params, count, option, &text);
    if (*present) {
        uint32_t value;
        bool     valid = text && *text && strspn(text, "0123456789") == strlen(text) &&
                     parse_uint32_value(text, 10, &value) && value >= 2 && value < NUM_SECTORS_HD;
        free(text);
        if (!valid) {
            log_message(LOG_ERROR, "Invalid header sector for %s.\n", option);
            return ERRORLEVEL_BAD_PARAMS;
        }
        *sector = (int)value;
    }
    return ERRORLEVEL_OK;
}

#endif
