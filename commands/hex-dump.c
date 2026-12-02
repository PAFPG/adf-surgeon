#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/adf_print_sector_details.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_HEX_DUMP "dump"
#define CMD_HEX_DUMP_PARAMS "<adf> <sectors>"
#define CMD_HEX_DUMP_DESC "Print sector(s) as hex view"
#define CMD_HEX_DUMP_PARAMS_VALUES \
    "  " PARAM_ADF                 \
    "  " PARAM_SECTORS
#define CMD_HEX_DUMP_EXAMPLE           \
    "  " CMD_HEX_DUMP                  \
    " disk.adf 10 = print sector 10\n" \
    "  " CMD_HEX_DUMP " disk.adf 0,1 = print sectors 0 and 1 (bootblock)"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    ADF_File* adf = NULL;
    vector_t  sectors;
    vector_init(&sectors);

    errorlevel = open_adf_arg(params_count, params, 4, &command_hex_dump, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK)
        goto cleanup;

    errorlevel = parse_and_validate_sectors(params[3], &sectors, adf);
    if (errorlevel != ERRORLEVEL_OK)
        goto cleanup;

    adf_display_sector_hex(adf, &sectors);

cleanup:
    vector_cleanup(&sectors);
    if (adf)
        adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(hex_dump, HEX_DUMP, 2, true, "sector");
