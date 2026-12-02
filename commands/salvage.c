#include <stdio.h>

#include "../utils/constants.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/salvage.h"
#include "../utils/utils-file.h"
#include "command.h"
#include "commands.h"

#define CMD_SALVAGE "salvage"
#define CMD_SALVAGE_PARAMS "<adf> [output_dir]"
#define CMD_SALVAGE_PARAMS_VALUES \
    "  " PARAM_ADF                \
    "  [output_dir] = destination directory (defaults to the ADF filename without extension)\n"
#define CMD_SALVAGE_DESC "Recover files from an ADF without relying on filesystem anchors"
#define CMD_SALVAGE_EXAMPLE                                                      \
    "  recover files disk.adf - recover files from disk.adf to disk directory\n" \
    "  recover files disk.adf recovered - recover files to recovered directory"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    char*     output_dir = NULL;
    char      output_directory[MAX_PATH_LENGTH];

    errorlevel = open_adf_arg(params_count, params, 3, &command_salvage, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count >= 4) {
        output_dir = params[3];
        errorlevel = validate_string(output_dir, "output_dir");
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else {
        if (!get_default_extraction_directory(params[2], output_directory, sizeof(output_directory))) {
            log_message(LOG_ERROR, "Unable to derive the default output directory.\n");
            errorlevel = ERRORLEVEL_BAD_PARAMS;
            goto cleanup;
        }
#ifndef __linux__
        if (ensure_directory_exists(output_directory) != FN_OK) {
            errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
            goto cleanup;
        }
#endif
        output_dir = output_directory;
    }

    errorlevel = adf_salvage(adf, output_dir);

cleanup:
    if (adf) adf_free(adf);
    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(salvage, SALVAGE, 2, true, "recover", "files");