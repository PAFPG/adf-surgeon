#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"
#include "commands.h"

#define CMD_LIST_BADS "list-bad"
#define CMD_LIST_BADS_PARAMS "<adf> [--tracks]"
#define CMD_LIST_BADS_DESC "List bad sectors on disk (Greaseweazle bad sector marker)"
#define CMD_LIST_BADS_PARAMS_VALUES \
    "  " PARAM_ADF                  \
    "  " PARAM_TRACKS
#define CMD_LIST_BADS_EXAMPLE        \
    "  " CMD_LIST_BADS               \
    " disk.adf = show bad sectors\n" \
    "  " CMD_LIST_BADS " disk.adf --tracks = show bad tracks"

static int execute(int params_count, char* params[]) {
    int errorlevel = EXIT_SUCCESS;

    ADF_File* adf = NULL;

    int use_tracks = check_param(&params_count, params, "--tracks");

    errorlevel = open_adf_arg(params_count, params, 3, &command_list_bads, 2, &adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    size_t bad_sectors = adf_list_bad_sectors_dt(adf, use_tracks);

    if (show_messages) {
        if (bad_sectors > 0) {
            printf("%zu bad sectors found.\n", bad_sectors);
        } else {
            printf("No bad sectors found.\n");
        }
    }
    errorlevel = bad_sectors;

cleanup:
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(list_bads, LIST_BADS, 2, true, "sector");