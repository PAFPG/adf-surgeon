#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "metadata_args.h"

#define CMD_COMMENT "comment"
#define CMD_COMMENT_PARAMS "<adf> <amiga_path> <comment>"
#define CMD_COMMENT_PARAMS_VALUES \
    "  " PARAM_ADF                \
    "  " PARAM_AMIGA_FILEDIR_PATH \
    "  comment = comment to set (up to 79 characters)"
#define CMD_COMMENT_DESC "Set comment of file or directory in ADF"
#define CMD_COMMENT_EXAMPLE "  " CMD_COMMENT " disk.adf s/startup-sequence \"Boot script\""

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;

    errorlevel = validate_param_count_full(params_count, 5, CMD_COMMENT, CMD_COMMENT_PARAMS, CMD_COMMENT_PARAMS_VALUES, CMD_COMMENT_DESC, CMD_COMMENT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count != 5) return ERRORLEVEL_BAD_PARAMS;
    if (strlen(params[4]) > MAX_COMMENT_LENGTH) {
        log_message(LOG_ERROR, "Comment too long, limit: %d\n", MAX_COMMENT_LENGTH);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf = image_read(params[2]);
    errorlevel = validate_metadata_image(adf, params[2], true);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    replace_backslash_with_slash(params[3]);
    errorlevel = adf_set_comment(adf, params[3], params[4]);
    if (errorlevel == FN_OK) {
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            printf("Comment for %s%s%s set to \"%s\".\n", C_FIL, params[3], C_RST, params[4]);
        }
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(comment, COMMENT, 2, false, "fs");