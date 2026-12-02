#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/color.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "metadata_args.h"

#define CMD_PROTECT "protect"
#define CMD_PROTECT_PARAMS "<adf> <amiga_path> <[+-]hsparwed>"
#define CMD_PROTECT_PARAMS_VALUES \
    "  " PARAM_ADF                \
    "  " PARAM_AMIGA_FILEDIR_PATH \
    "  attributes = optional + or -, then h,s,p,a,r,w,e,d"
#define CMD_PROTECT_DESC "Change protection attributes of file or directory in ADF"
#define CMD_PROTECT_EXAMPLE "  " CMD_PROTECT " disk.adf s/startup-sequence +sp"

static bool is_valid_attributes(const char* attributes) {
    size_t start = attributes[0] == '+' || attributes[0] == '-' ? 1 : 0;
    if (attributes[start] == '\0') return false;

    for (const char* attribute = attributes + start; *attribute; ++attribute) {
        if (!strchr("hsparwed", *attribute)) return false;
    }
    return true;
}

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;

    errorlevel = validate_param_count_full(params_count, 5, CMD_PROTECT, CMD_PROTECT_PARAMS, CMD_PROTECT_PARAMS_VALUES, CMD_PROTECT_DESC, CMD_PROTECT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count != 5) return ERRORLEVEL_BAD_PARAMS;
    if (!is_valid_attributes(params[4])) {
        log_message(LOG_ERROR, "Attributes must use h,s,p,a,r,w,e,d, optionally prefixed with + or -.\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    adf = image_read(params[2]);
    errorlevel = validate_metadata_image(adf, params[2], true);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    replace_backslash_with_slash(params[3]);
    errorlevel = adf_set_protection(adf, params[3], params[4]);
    if (errorlevel == FN_OK) {
        if (adf_write(adf) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
        if (show_messages) {
            printf("Protection attributes for %s%s%s set to %s.\n", C_FIL, params[3], C_RST, params[4]);
        }
    }

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(protect, PROTECT, 2, false, "fs");