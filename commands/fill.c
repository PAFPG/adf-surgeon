#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_FILL "fill"
#define CMD_FILL_PARAMS "<string|hex> <adf> <sectors> <fill_string|fill_hex>"
#define CMD_FILL_PARAMS_VALUES \
    "  " PARAM_STRING_HEX_TYPE \
    "  " PARAM_ADF             \
    "  " PARAM_SECTORS         \
    "  " PARAM_STRING_HEX
#define CMD_FILL_DESC "Fill given sectors with string or hex values"
#define CMD_FILL_EXAMPLE                                                    \
    "  " CMD_FILL                                                           \
    " string disk.adf 150 \"DOS\" - fills sector 150 with \"DOS\" string\n" \
    "  " CMD_FILL                                                           \
    " hex disk.adf T40.0 DEADBEEF - fills track 40.0 with hex value 0xDEADBEEF"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 6, CMD_FILL, CMD_FILL_PARAMS, CMD_FILL_PARAMS_VALUES, CMD_FILL_DESC, CMD_FILL_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    adf_file_name = params[3];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[4], sectors, adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* search_string = params[5];

    if (strcmp(subcommand, "hex") == 0) {
        size_t   binary_size;
        uint8_t* binary_data;
        hex_string_to_binary(search_string, &binary_data, &binary_size);
        if (!binary_data) {
            log_message(LOG_ERROR, "Empty hex fill pattern.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        errorlevel = adf_fill_sectors(adf, sectors, (const char*)binary_data, binary_size);
        free(binary_data);

    } else if (strcmp(subcommand, "string") == 0) {
        if (!*search_string) {
            log_message(LOG_ERROR, "Empty string fill pattern.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
        errorlevel = adf_fill_sectors(adf, sectors, search_string, strlen(search_string));
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) printf("Sectors filled.\n");

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(fill, FILL, 3, false, "sector");
