#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_print_sector_details.h"
#include "../entities/vector.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_SHOW "show"
#define CMD_SHOW_PARAMS "<adf> <sector> [--type=X]"
#define CMD_SHOW_DESC "Show detailed AmigaDOS blocks fields description"
#define CMD_SHOW_PARAMS_VALUES \
    "  " PARAM_ADF             \
    "  " PARAM_SECTORS         \
    "  " PARAM_OVERRIDE_BLOCK_TYPE
#define CMD_SHOW_EXAMPLE                                   \
    "  block show disk.adf 880 = show Rootblock details\n" \
    "  block show disk.adf 1045 = show block 1045 details"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    int       block_type = -1;
    char*     force_type = NULL;
    vector_t  sectors;
    vector_init(&sectors);

    if (parse_string_argument(params, &params_count, "--type", &force_type)) {
        block_type = get_block_type_by_slug(force_type);
    }

    remove_dashed_arguments(&params_count, params);

    errorlevel = open_adf_arg(params_count, params, 4, &command_show, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[3], &sectors, NULL);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    errorlevel = validate_sectors_adf(adf, &sectors);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    adf_show_sector_details(adf, &sectors, block_type);

cleanup:
    vector_cleanup(&sectors);
    if (adf) adf_free(adf);
    if (force_type != NULL) free(force_type);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP_OPERATION(show, SHOW, 2, true, "block", "show");
