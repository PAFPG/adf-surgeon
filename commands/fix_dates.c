#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_FIX_DATES "fix-dates"
#define CMD_FIX_DATES_PARAMS "<adf>"
#define CMD_FIX_DATES_DESC "Fix wrong dates (set to future or unset) setting them to the date of last disk modification (taken from rootblock)"
#define CMD_FIX_DATES_PARAMS_VALUES \
    "  " PARAM_ADF
#define CMD_FIX_DATES_EXAMPLE \
    "  " CMD_FIX_DATES " disk.adf - fix dates on disk.adf"

static int execute(int params_count, char *params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File *adf = NULL;

    errorlevel = validate_param_count_full(params_count, 3, CMD_FIX_DATES, CMD_FIX_DATES_PARAMS, CMD_FIX_DATES_PARAMS_VALUES, CMD_FIX_DATES_DESC, CMD_FIX_DATES_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count != 3) return ERRORLEVEL_BAD_PARAMS;

    char *adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_dos_adf(adf, adf_file_name, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = adf_fix_dates(adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (adf_write(adf) != FN_OK) errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    else if (show_messages) printf(test_run ? "Dry run: incorrect dates would be fixed.\n" : "Incorrect dates fixed.\n");

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(fix_dates, FIX_DATES, 2, false, "fs", "normalize-dates");
