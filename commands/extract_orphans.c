#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_EXTRACT_ORPHANS "extract-orphans"
#define CMD_EXTRACT_ORPHANS_PARAMS "<adf> [output_dir]"
#define CMD_EXTRACT_ORPHANS_PARAMS_VALUES \
    "  " PARAM_ADF                        \
    "  " PARAM_OUTPUT_DIR
#define CMD_EXTRACT_ORPHANS_DESC "Extract orphaned files (files without headers and/or incomplete blocks) from ADF"
#define CMD_EXTRACT_ORPHANS_EXAMPLE                                                     \
    "  recover orphans disk.adf - extract orphans from disk.adf to current directory\n" \
    "  recover orphans disk.adf my_dir\\disk1 - extract orphans from disk.adf to my_dir\\disk1 directory"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    char*     output_dir = NULL;

    errorlevel = open_adf_arg(params_count, params, 3, &command_extract_orphans, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (params_count >= 4) {
        output_dir = params[3];
        errorlevel = validate_string(output_dir, "output_dir");
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    }

    errorlevel = adf_extract_orphans(adf, output_dir);

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(extract_orphans, EXTRACT_ORPHANS, 2, true, "recover", "orphans");
