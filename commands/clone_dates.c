#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_CLONE_DATES "clone-dates"
#define CMD_CLONE_DATES_PARAMS "<source_adf> <dest_adf>"
#define CMD_CLONE_DATES_PARAMS_VALUES \
    "  " PARAM_SOURCE_ADF             \
    "  " PARAM_DEST_ADF
#define CMD_CLONE_DATES_DESC "Clone dates of same files/dirs from source ADF to dest ADF"
#define CMD_CLONE_DATES_EXAMPLE \
    "  " CMD_CLONE_DATES        \
    " source.adf dest.adf - clones dates from source.adf to dest.adf"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* source_adf = NULL;
    ADF_File* dest_adf = NULL;

    errorlevel = validate_param_count_full(params_count, 4, CMD_CLONE_DATES, CMD_CLONE_DATES_PARAMS, CMD_CLONE_DATES_PARAMS_VALUES, CMD_CLONE_DATES_DESC, CMD_CLONE_DATES_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count != 4) return ERRORLEVEL_BAD_PARAMS;

    char* source_file = params[2];
    source_adf = image_read(source_file);
    errorlevel = validate_dos_adf(source_adf, source_file, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* dest_file = params[3];
    dest_adf = image_read(dest_file);
    errorlevel = validate_dos_adf(dest_adf, dest_file, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = adf_clone_dates(source_adf, dest_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (adf_write(dest_adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    else if (show_messages) printf(test_run ? "Dry run: matching dates would be cloned.\n" : "Dates cloned.\n");

cleanup:
    if (source_adf) adf_free(source_adf);
    if (dest_adf) adf_free(dest_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(clone_dates, CLONE_DATES, 2, false, "fs", "copy-dates");
