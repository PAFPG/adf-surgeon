#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_WIPE_BY_HEADER "wipe-by-header-key"
#define CMD_WIPE_BY_HEADER_PARAMS "<adf> <header>"
#define CMD_WIPE_BY_HEADER_DESC "Wipe sectors having reference to this header (file/dir)"
#define CMD_WIPE_BY_HEADER_PARAMS_VALUES \
    "  " PARAM_ADF                       \
    "  header = header sector using decimal digits only, from 2 to the last sector (hexadecimal is not accepted)\n"
#define CMD_WIPE_BY_HEADER_EXAMPLE \
    "  dev wipe-by-header-key disk.adf 1000 = wipe sectors with reference to 1000 as file/dir header\n"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;

    errorlevel = validate_param_count_full(params_count, 4, CMD_WIPE_BY_HEADER, CMD_WIPE_BY_HEADER_PARAMS, CMD_WIPE_BY_HEADER_PARAMS_VALUES, CMD_WIPE_BY_HEADER_DESC, CMD_WIPE_BY_HEADER_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    uint32_t header_key = 0;
    if (strspn(params[3], "0123456789") != strlen(params[3]) ||
        !parse_uint32_value(params[3], 10, &header_key) ||
        header_key < 2 || header_key >= adf->num_sectors) {
        log_message(LOG_ERROR, "Invalid header sector '%s': use decimal digits only, in range 2..%u.\n",
                    params[3], (unsigned)(adf->num_sectors - 1));
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    errorlevel = adf_wipe_by_header_key(adf, header_key);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (show_messages) {
        if (!is_adf_dirty(adf))
            printf("No sectors matched header key %u (0 sectors changed).\n", header_key);
        else
            printf(test_run ? "Dry run: sectors for header key %u would be wiped.\n"
                            : "Sectors for header key %u wiped.\n",
                   header_key);
    }
    if (adf_write(adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(wipe_by_header_key, WIPE_BY_HEADER, 2, false, "dev", "wipe-by-header-key");
