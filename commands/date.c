#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/utils.h"
#include "metadata_args.h"

#define CMD_DATE "date"
#define CMD_DATE_PARAMS "<adf> <amiga_path> [new_date]"
#define CMD_DATE_DESC "Get/set date of file/directory in ADF"
#define CMD_DATE_PARAMS_VALUES    \
    "  " PARAM_ADF                \
    "  " PARAM_AMIGA_FILEDIR_PATH \
    "  " PARAM_DATE
#define CMD_DATE_EXAMPLE                                                  \
    "  " CMD_DATE                                                         \
    " disk.adf s/startup-sequence - display date of s/startup-sequence\n" \
    "  " CMD_DATE " disk.adf fonts \"20.02.2024 12:34:56.78\" - set date of fonts directory"

static int
execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    char*     adf_file_name = NULL;
    char*     amiga_file_path = NULL;
    char*     new_date = NULL;

    if (params_count > 5 || (params_count == 4 && out) ||
        (params_count == 5 && params[4][0] == '-')) return ERRORLEVEL_BAD_PARAMS;

    errorlevel = validate_param_count_full(params_count, 4, CMD_DATE, CMD_DATE_PARAMS, CMD_DATE_PARAMS_VALUES, CMD_DATE_DESC, CMD_DATE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_metadata_image(adf, adf_file_name, params_count == 5);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    amiga_file_path = params[3];
    errorlevel = validate_string(amiga_file_path, "amiga_file_path");
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count == 5) {
        new_date = params[4];
        errorlevel = validate_string(new_date, "new_date");
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    if (new_date == NULL) {
        if (adf_find_file_or_dir_header_block(adf, amiga_file_path) == FN_FAIL) {
            log_message(LOG_ERROR, "File/dir not found.\n");
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
            goto cleanup;
        }
        adf_get_date(adf, amiga_file_path);
    } else {
        // set
        errorlevel = adf_set_date(adf, amiga_file_path, new_date);
        if (errorlevel == FN_OK) {
            if (adf_write(adf) != FN_OK) {
                errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
                goto cleanup;
            }
            if (show_messages) {
                printf("Date of %s%s%s changed to %s.\n", C_FIL, amiga_file_path, C_RST, new_date);
            }
        }
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(date, DATE, 2, false, "fs");
