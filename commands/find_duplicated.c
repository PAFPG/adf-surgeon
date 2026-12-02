#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/logs.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_FIND_DUPLICATED "duplicates"
#define CMD_FIND_DUPLICATED_PARAMS "<subcommand> <adf> [--skip-empty]"
#define CMD_FIND_DUPLICATED_PARAMS_VALUES \
    "  subcommand = tracks | sectors\n"   \
    "  " PARAM_ADF                        \
    "  --skip-empty = do not check \"empty\" sectors/tracks"
#define CMD_FIND_DUPLICATED_DESC "Find duplicated sectors or tracks in ADF"
#define CMD_FIND_DUPLICATED_EXAMPLE                           \
    "  " CMD_FIND_DUPLICATED                                  \
    " tracks disk.adf - list duplicated tracks in disk.adf\n" \
    "  " CMD_FIND_DUPLICATED                                  \
    " sectors disk.adf --skip-empty - list duplicated sectors in disk.adf, but skip empty sectors"
// #define CMD_FIND_DUPLICATED_RETURN "number of same tracks"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     source_file = NULL;
    ADF_File* source_adf = NULL;

    int skip_empty = check_param(&params_count, params, "--skip-empty");

    errorlevel = validate_param_count_full(params_count, 4, CMD_FIND_DUPLICATED, CMD_FIND_DUPLICATED_PARAMS, CMD_FIND_DUPLICATED_PARAMS_VALUES, CMD_FIND_DUPLICATED_DESC, CMD_FIND_DUPLICATED_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* subcommand = params[2];

    source_file = params[3];
    source_adf = image_read(source_file);
    errorlevel = validate_adf(source_adf, source_file);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    size_t same_tracks = 0;
    size_t same_sectors = 0;

    bool subcommand_tracks = strcmp(subcommand, "tracks") == 0;
    bool subcommand_sectors = strcmp(subcommand, "sectors") == 0;

    if (subcommand_tracks) {
        same_tracks = adf_find_duplicated_tracks(source_adf, skip_empty);
    } else if (subcommand_sectors) {
        same_sectors = adf_find_duplicated_sectors(source_adf, skip_empty);
    } else {
        log_message(LOG_ERROR, "Unknown subcommand: %s\n", subcommand);
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (subcommand_tracks) {
        if (show_messages) {
            if (same_tracks > 0) {
                printf("Found %zu duplicated tracks.\n", same_tracks);
            } else {
                printf("No duplicated tracks have been found.\n");
            }
        }
        errorlevel = exit_code_from_count(same_tracks);
    }

    if (subcommand_sectors) {
        if (show_messages) {
            if (same_sectors > 0) {
                printf("Found %zu duplicated sectors.\n", same_sectors);
            } else {
                printf("No duplicated sectors have been found.\n");
            }
        }
        errorlevel = exit_code_from_count(same_sectors);
    }

cleanup:
    if (source_adf) adf_free(source_adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(find_duplicated, FIND_DUPLICATED, 3, true, "sector");
