#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_PATCH "patch"
#define CMD_PATCH_PARAMS "<hex|string|byte|word|long> <adf> <sector> <offset> <string|hex|byte|word|long>"
#define CMD_PATCH_DESC "Patch bytes at given offset in sector, specify byte|word|long in decimal"
#define CMD_PATCH_PARAMS_VALUES                \
    "  " PARAM_STRING_HEX_TYPE                 \
    "  " PARAM_ADF                             \
    "  " PARAM_SECTOR                          \
    "  offset = offset (in bytes) in sector\n" \
    "  " PARAM_STRING_HEX
#define CMD_PATCH_EXAMPLE \
    "  " CMD_PATCH " hex disk.adf 1000 20 \"DE AD\" = patch hex bytes \"DE AD\" at offset 20 in sector 1000\n"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 7, CMD_PATCH, CMD_PATCH_PARAMS, CMD_PATCH_PARAMS_VALUES, CMD_PATCH_DESC, CMD_PATCH_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    adf_file_name = params[3];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    parse_sectors_string_dt(params[4], sectors);
    errorlevel = validate_sectors_adf(adf, sectors);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* offset_end = NULL;
    long  offset = strtol(params[5], &offset_end, 10);
    if (offset_end == params[5] || *offset_end != '\0' || offset < 0 || offset >= SECTOR_SIZE) {
        log_message(LOG_ERROR, "Invalid offset '%s': expected a decimal value from 0 to %u.\n",
                    params[5], (unsigned)(SECTOR_SIZE - 1));
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    char*  patch_string = params[6];
    size_t patch_size = strcmp(subcommand, "string") == 0 ? strlen(patch_string)
                        : strcmp(subcommand, "byte") == 0 ? sizeof(uint8_t)
                        : strcmp(subcommand, "word") == 0 ? sizeof(uint16_t)
                        : strcmp(subcommand, "long") == 0 ? sizeof(uint32_t)
                                                          : 0;
    size_t remaining = SECTOR_SIZE - (size_t)offset;
    if (patch_size > remaining) {
        log_message(LOG_ERROR, "Data exceeds sector size.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (strcmp(subcommand, "hex") == 0) {
        // Convert hex string to binary data
        size_t   binary_size = 0;
        uint8_t* binary_data = NULL;
        hex_string_to_binary(patch_string, &binary_data, &binary_size);
        if (!binary_data || binary_size == 0 || binary_size > remaining) {
            if (binary_data) free(binary_data);
            log_message(LOG_ERROR, binary_size > remaining
                                       ? "Data exceeds sector size.\n"
                                       : "Unable to decode hex patch data.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        adf_write_buffer_to_sector(adf, sectors->data[0], offset, binary_data, binary_size);
        free(binary_data);
    } else if (strcmp(subcommand, "string") == 0) {
        adf_write_buffer_to_sector(adf, sectors->data[0], offset, patch_string, strlen(patch_string));
    } else if (strcmp(subcommand, "byte") == 0) {
        uint8_t patch_byte = atoi(patch_string) & 0xff;
        adf_write_buffer_to_sector(adf, sectors->data[0], offset, (uint8_t*)&patch_byte, sizeof(patch_byte));
    } else if (strcmp(subcommand, "word") == 0) {
        uint16_t patch_word = atoi(patch_string) & 0xffff;
        uint16_t patch_word_be = swap_uint16_endian(patch_word);
        adf_write_buffer_to_sector(adf, sectors->data[0], offset, (uint8_t*)&patch_word_be, sizeof(patch_word));
    } else if (strcmp(subcommand, "long") == 0) {
        uint32_t patch_long = atoi(patch_string) & 0xffffffff;
        uint32_t patch_long_be = swap_uint32_endian(patch_long);
        adf_write_buffer_to_sector(adf, sectors->data[0], offset, (uint8_t*)&patch_long_be, sizeof(patch_long));
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) printf("Sector patched.\n");

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(patch, PATCH, 3, false, "sector");
