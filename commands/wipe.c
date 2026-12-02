#include <stdio.h>
#include <string.h>

#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../utils/utils.h"
#include "command.h"

#define CMD_WIPE "wipe"
#define CMD_WIPE_PARAMS "<adf> <sectors> [--update-bam]"
#define CMD_WIPE_DESC "Wipe sectors (with zeroes)"
#define CMD_WIPE_PARAMS_VALUES \
    "  " PARAM_ADF             \
    "  " PARAM_SECTORS         \
    "  --update-bam = set wiped sectors as free in Block Allocation Map\n"
#define CMD_WIPE_EXAMPLE \
    "  " CMD_WIPE " disk.adf 1000,1010 --update-bam = wipe sectors 1000 and 1010 and mark them as free in BAM"

static int execute(int params_count, char* params[]) {
    int       errorlevel = EXIT_SUCCESS;
    char*     adf_file_name = NULL;
    ADF_File* adf = NULL;
    vector_t* sectors = malloc(sizeof(vector_t));
    vector_init(sectors);

    int update_bam = check_param(&params_count, params, "--update-bam");

    errorlevel = validate_param_count_full(params_count, 4, CMD_WIPE, CMD_WIPE_PARAMS, CMD_WIPE_PARAMS_VALUES, CMD_WIPE_DESC, CMD_WIPE_EXAMPLE, params[0]);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    // Call wipe_sectors function with parsed arguments
    adf_file_name = params[2];
    adf = image_read(adf_file_name);
    errorlevel = validate_adf(adf, adf_file_name);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    errorlevel = parse_and_validate_sectors(params[3], sectors, adf);
    if (errorlevel != ERRORLEVEL_OK) goto cleanup;

    if (update_bam && !adf->bitmap_block) {
        fprintf(stderr, "Cannot update BAM: bitmap block not found.\n");
        errorlevel = ERRORLEVEL_COMMAND_ERROR;
        goto cleanup;
    }
    adf_wipe_sectors_dt(adf, sectors);

    if (update_bam) {
        adf_set_bam_dt(adf, sectors, false);
    }

    if (adf_write(adf) != FN_OK) {
        errorlevel = ERRORLEVEL_FILE_ACCESS_ERROR;
        goto cleanup;
    }
    if (show_messages) {
        printf("Sector(s) wiped succesfully.\n");
    }

cleanup:
    vector_cleanup(sectors);
    free(sectors);
    if (adf) adf_free(adf);

    return errorlevel;
}

DEFINE_COMMAND_ADF_GROUP(wipe, WIPE, 2, false, "sector");
