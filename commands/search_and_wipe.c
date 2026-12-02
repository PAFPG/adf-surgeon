#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_SAW "wipe-matching"
#define CMD_SAW_PARAMS "<hex|string> <adf> <hex|string> [--starts-with]"
#define CMD_SAW_DESC "Wipe sectors which contains given string/hex"
#define CMD_SAW_PARAMS_VALUES  \
    "  " PARAM_STRING_HEX_TYPE \
    "  " PARAM_ADF             \
    "  " PARAM_STRING_HEX      \
    "  --starts-with = only sectors starting with match"
#define CMD_SAW_EXAMPLE                                                   \
    "  " CMD_SAW                                                          \
    " string disk.adf PARADOX = wipe sectors containing PARADOX string\n" \
    "  " CMD_SAW " hex disk.adf \"4B 52 5A 59\" --starts-with = wipe sectors which starts with given hex value"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;

    bool starts_with = check_param(&params_count, params, "--starts-with");

    errorlevel = validate_param_count_full(params_count, 5, CMD_SAW, CMD_SAW_PARAMS, CMD_SAW_PARAMS_VALUES, CMD_SAW_DESC, CMD_SAW_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    adf_file_name = params[3];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* search_string = params[4];

    if (strcmp(subcommand, "hex") == 0) {
        size_t   binary_size;
        uint8_t* binary_data;
        hex_string_to_binary(search_string, &binary_data, &binary_size);

        if (!binary_data || binary_size > SECTOR_SIZE) {
            if (binary_data) free(binary_data);
            log_message(LOG_ERROR, "Pattern must contain 1 to 512 bytes.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        errorlevel = adf_search_and_wipe(adf, binary_data, binary_size, starts_with);
        free(binary_data);
    } else if (strcmp(subcommand, "string") == 0) {
        size_t length = strlen(search_string);
        if (!length || length > SECTOR_SIZE) {
            log_message(LOG_ERROR, "Pattern must contain 1 to 512 bytes.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        errorlevel = adf_search_and_wipe(adf, (uint8_t*)search_string, length, starts_with);
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    if (errorlevel == 0) goto cleanup;
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    } else {
        errorlevel = exit_code_from_count(errorlevel);
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(search_and_wipe, SAW, 3, false, "sector");
