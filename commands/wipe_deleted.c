#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_WIPE_DELETED "wipe-deleted"
#define CMD_WIPE_DELETED_PARAMS "<adf>"
#define CMD_WIPE_DELETED_DESC "Wipe sectors of deleted files"
#define CMD_WIPE_DELETED_PARAMS_VALUES \
    "  " PARAM_ADF
#define CMD_WIPE_DELETED_EXAMPLE \
    "  clean deleted disk.adf = wipe sectors which belongs to deleted files\n"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;

    errorlevel = validate_param_count_full(params_count, 3, CMD_WIPE_DELETED, CMD_WIPE_DELETED_PARAMS, CMD_WIPE_DELETED_PARAMS_VALUES, CMD_WIPE_DELETED_DESC, CMD_WIPE_DELETED_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (params_count != 3) return ERRORLEVEL_BAD_PARAMS;

    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_dos_adf(adf, adf_file_name, false);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (!adf->bitmap_block) {
        log_message(LOG_ERROR, "BAM not found.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }

    errorlevel = adf_wipe_deleted(adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) {
        if (!is_adf_dirty(adf))
            printf("No deleted file sectors needed wiping (0 sectors changed).\n");
        else
            printf(test_run ? "Dry run: deleted file sectors would be wiped.\n" : "Deleted file sectors wiped.\n");
    }

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(wipe_deleted, WIPE_DELETED, 2, false, "clean", "deleted");
