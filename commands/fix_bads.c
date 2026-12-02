#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_FIX_BADS "restore-bad"
#define CMD_FIX_BADS_PARAMS "<source_adf> <dest_adf>"
#define CMD_FIX_BADS_PARAMS_VALUES \
    "  " PARAM_SOURCE_ADF          \
    "  " PARAM_DEST_ADF
#define CMD_FIX_BADS_DESC "Copy good sectors from source ADF to destination ADF (if it contains bad sector marker in corresponding sector)"
#define CMD_FIX_BADS_EXAMPLE \
    "  " CMD_FIX_BADS        \
    " disk1.adf disk2.adf - fix bad sectors in disk2.adf using good sectors from disk1.adf"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* source_adf = NULL;
    ADF_File* dest_adf = NULL;

    errorlevel = validate_param_count_full(params_count, 4, CMD_FIX_BADS, CMD_FIX_BADS_PARAMS, CMD_FIX_BADS_PARAMS_VALUES, CMD_FIX_BADS_DESC, CMD_FIX_BADS_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* source_adf_file_name = params[2];
    char* dest_adf_file_name = params[3];

    source_adf = image_read(source_adf_file_name);
    errorlevel = validate_adf(source_adf, source_adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    dest_adf = image_read(dest_adf_file_name);
    errorlevel = validate_adf(dest_adf, dest_adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = adf_fix_bad_sectors(source_adf, dest_adf);

    if (errorlevel == FN_FAIL) {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    } else if (adf_write(dest_adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    } else {
        errorlevel = exit_code_from_count(errorlevel);
    }

cleanup:
    if (source_adf) adf_free(source_adf);
    if (dest_adf) adf_free(dest_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(fix_bads, FIX_BADS, 2, false, "sector");
