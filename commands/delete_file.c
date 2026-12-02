#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/utils.h"
#include "metadata_args.h"

#define CMD_DELETE "delete"
#define CMD_DELETE_PARAMS "<adf> <amiga_path> [--header=XXXX] [--wipe]"
#define CMD_DELETE_DESC "Delete file/dir in ADF"
#define CMD_DELETE_PARAMS_VALUES  \
    "  " PARAM_ADF                \
    "  " PARAM_AMIGA_FILEDIR_PATH \
    "  " PARAM_HEADER             \
    "  --wipe = wipe sectors of deleted file"

#define CMD_DELETE_EXAMPLE                                        \
    "  " CMD_DELETE                                               \
    " disk.adf s/startup-sequence - deletes s/startup-sequence\n" \
    "  " CMD_DELETE                                               \
    " disk.adf fonts - deletes fonts directory (with contents)"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;

    int  header = -1;
    bool has_header;
    errorlevel = parse_metadata_sector(params, &params_count, "--header", &header, &has_header);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    int wipe = check_param(&params_count, params, "--wipe");

    if (params_count > 4) return ERRORLEVEL_BAD_PARAMS;

    errorlevel = validate_param_count_full(params_count, 4, CMD_DELETE, CMD_DELETE_PARAMS, CMD_DELETE_PARAMS_VALUES, CMD_DELETE_DESC, CMD_DELETE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_metadata_image(adf, adf_file_name, true);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (has_header) {
        errorlevel = validate_sector_adf(adf, header);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    int result = adf_delete_file(adf, params[3], header, wipe);

    if (result == 1) {
        errorlevel = ERRORLEVEL_OK;
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            printf("Deleted %s%s%s%s.\n", C_FIL, params[3], C_RST, wipe ? " and wiped its sectors" : "");
        }
    } else {
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(delete, DELETE, 2, false, "fs");
