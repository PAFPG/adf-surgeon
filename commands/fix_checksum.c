#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_FIX_CHECKSUM "fix-checksum"
#define CMD_FIX_CHECKSUM_PARAMS "<adf> <sectors>"
#define CMD_FIX_CHECKSUM_PARAMS_VALUES \
    "  " PARAM_ADF                     \
    "  " PARAM_SECTORS
#define CMD_FIX_CHECKSUM_DESC "Recalculate checksum of given block (if it contains checksum)"
#define CMD_FIX_CHECKSUM_EXAMPLE                                                 \
    "  block checksum-recalculate disk.adf 1200 - fix checksum in sector 1200\n" \
    "  block checksum-recalculate disk.adf 0 - fix checksum of bootblock\n"      \
    "  block checksum-recalculate disk.adf 880 - fix checksum of rootblock"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* dest_adf = NULL;
    vector_t  sectors;
    vector_init(&sectors);

    if (params_count > 4) {
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }
    errorlevel = open_adf_arg(params_count, params, 4, &command_fix_checksum, 2, &dest_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[3], &sectors, dest_adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = adf_fix_checksum(dest_adf, &sectors);
    if (errorlevel != FN_OK) goto cleanup;
    if (adf_write(dest_adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
    }

cleanup:
    vector_cleanup(&sectors);
    if (dest_adf) adf_free(dest_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(fix_checksum, FIX_CHECKSUM, 2, true, "block", "checksum-recalculate");
