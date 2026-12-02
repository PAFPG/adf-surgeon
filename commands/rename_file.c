#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/utils.h"
#include "../utils/utils-file.h"
#include "metadata_args.h"

#define CMD_RENAME "rename"
#define CMD_RENAME_PARAMS "<adf> <amiga_path> <amiga_name> [--header=XXXX]"
#define CMD_RENAME_PARAMS_VALUES  \
    "  " PARAM_ADF                \
    "  " PARAM_AMIGA_FILEDIR_PATH \
    "  " PARAM_AMIGA_FILEDIR_NAME \
    "  " PARAM_HEADER
#define CMD_RENAME_DESC "Rename file or directory in ADF"
#define CMD_RENAME_EXAMPLE                                                                                                  \
    "  " CMD_RENAME                                                                                                         \
    " disk.adf s/startup-sequence startup-sequence.old - rename startup-sequence in s direectory to startup-sequence.old\n" \
    "  " CMD_RENAME                                                                                                         \
    " disk.adf devs devices                            - rename devs directory to devices"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;

    int  header = -1;
    bool has_header;
    errorlevel = parse_metadata_sector(params, &params_count, "--header", &header, &has_header);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = validate_param_count_full(params_count, 5, CMD_RENAME, CMD_RENAME_PARAMS, CMD_RENAME_PARAMS_VALUES, CMD_RENAME_DESC, CMD_RENAME_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count > 5 || !params[4][0] || strpbrk(params[4], "/\\:")) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_metadata_image(adf, adf_file_name, true);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (has_header) {
        errorlevel = validate_sector_adf(adf, header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    if (strlen(params[4]) > (adf->is_lnfs ? MAX_LFN_NAME_LENGTH : MAX_NAME_LENGTH)) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
    } else {
        replace_backslash_with_slash(params[3]);
        if (adf_rename_file(adf, params[3], params[4], header) != FN_OK) {
            errorlevel = ERRORLEVEL_COMMAND_ERROR;
        } else {
            if (adf_write(adf) != FN_OK) {
                errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
                goto cleanup;
            }
            if (show_messages) {
                printf("Renamed %s%s%s to %s%s%s.\n", C_FIL, params[3], C_RST, C_FIL, params[4], C_RST);
            }
        }
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(rename, RENAME, 2, false, "fs");
