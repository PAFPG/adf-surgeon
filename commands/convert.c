#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "../utils/logs.h"
#include "command.h"

#define CMD_CONVERT "convert-position"
#define CMD_CONVERT_PARAMS "<from_format> <from> <to>"
#define CMD_CONVERT_PARAMS_VALUES                                                             \
    "  from_format  From parameter format (ch | sector | dec | hex)\n"                        \
    "  from         Position in file (sector/cylinder/head/hex/dec), e.g 7 or T5.1 or 07d0\n" \
    "  to           Converted position (ch | chs | sector | dec | hex | all)"
#define CMD_CONVERT_DESC "Convert between units: cylinder/head/sector, sector or dec/hex offset in file"
#define CMD_CONVERT_EXAMPLE                                                   \
    "  " CMD_CONVERT                                                          \
    " ch T40.0 sector   - converts track 40.0 into sector numbers\n"          \
    "  " CMD_CONVERT                                                          \
    " sector 1000 ch    - converts sector 1000 into cylinder/head notation\n" \
    "  " CMD_CONVERT                                                          \
    " sector 880 hex    - converts sector 880 into hex offset in ADF\n"       \
    "  " CMD_CONVERT                                                          \
    " dec 400000 all    - converts offset 400000 in ADF to all types (sector, cylinder, head, sector in track, hex)"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     search_string = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    errorlevel = validate_param_count_full(params_count, 5, CMD_CONVERT, CMD_CONVERT_PARAMS, CMD_CONVERT_PARAMS_VALUES, CMD_CONVERT_DESC, CMD_CONVERT_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    char* format_from = params[2];
    char* format_to = params[4];

    if (strcmp(format_from, "dec") != 0 &&
        strcmp(format_from, "hex") != 0 &&
        strcmp(format_from, "ch") != 0 &&
        strcmp(format_from, "sector") != 0) {
        log_message(LOG_ERROR, "Wrong dest_format\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (strcmp(format_from, "ch") == 0 || strcmp(format_from, "sector") == 0) {
        errorlevel = parse_and_validate_sectors(params[3], sectors, NULL);
        if (errorlevel != ERRORLEVEL_OK) goto cleanup;
    } else {
        search_string = params[3];
    }

    if (strcmp(format_to, "dec") != 0 &&
        strcmp(format_to, "hex") != 0 &&
        strcmp(format_to, "ch") != 0 &&
        strcmp(format_to, "chs") != 0 &&
        strcmp(format_to, "sector") != 0 &&
        strcmp(format_to, "all") != 0) {
        log_message(LOG_ERROR, "Wrong dest_format\n");
        errorlevel = ERRORLEVEL_BAD_PARAMS;
        goto cleanup;
    }

    if (strcmp(format_from, "dec") == 0 || strcmp(format_from, "hex") == 0) {
        int file_offset;
        if (strcmp(format_from, "dec") == 0) {
            file_offset = atoi(search_string);
        } else {
            file_offset = hex_string_to_int(search_string);
        }
        int sector, sector_offset;
        offset_to_logical_sector(file_offset, &sector, &sector_offset);
        vector_push_distinct(sectors, sector);
        adf_display_offset(sectors, format_to, sector_offset);
    } else if (strcmp(format_from, "sector") == 0 || (strcmp(format_from, "ch") == 0)) {
        adf_display_offset(sectors, format_to, 0);
    }

cleanup:
    vector_cleanup(sectors);
    free(sectors);

    return errorlevel;
}

DEFINE_COMMAND_NOADF_GROUP(convert, CONVERT, "sector");
