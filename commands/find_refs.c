#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_FIND_REFS "find-refs"
#define CMD_FIND_REFS_PARAMS "<adf> <sectors>"
#define CMD_FIND_REFS_PARAMS_VALUES \
    "  " PARAM_ADF                  \
    "  " PARAM_SECTORS
#define CMD_FIND_REFS_DESC "Find references to given sector number(s) in blocks"
#define CMD_FIND_REFS_EXAMPLE \
    "  block references disk.adf 1370     - find blocks mentioning sector 1370"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* adf = NULL;
    vector_t  sectors;
    vector_init(&sectors);

    remove_dashed_arguments(&params_count, params);

    errorlevel = open_adf_arg(params_count, params, 4, &command_find_refs, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[3], &sectors, adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    // assert DOS disk
    errorlevel = validate_dos(adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_find_sector_references(adf, &sectors);

cleanup:
    vector_cleanup(&sectors);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(find_refs, FIND_REFS, 2, true, "block", "references");
